@echo off
setlocal EnableExtensions DisableDelayedExpansion
title WoWPS - Datenpruefung 3
set "WPS_SELF=%~f0"
set "WPS_INPUT=%~f1"
powershell.exe -NoLogo -NoProfile -STA -NonInteractive -Command "$p = [IO.File]::ReadAllText($env:WPS_SELF) -split '(?m)^# POWERSHELL_BODY\r?$',2; if ($p.Count -ne 2) { exit 1 }; & ([scriptblock]::Create($p[1]))"
set "rc=%errorlevel%"
pause
exit /b %rc%
# POWERSHELL_BODY
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2.0
$auditSource=@'
using System.IO;
using System;
using System.Collections.Generic;
using System.Globalization;

// Only aggregate counts leave this class. No payload is decoded or exported.
public sealed class WpsArchiveAudit3 {
    public int IndexesRead, IndexesSkipped, Records, CompleteEntries, IncompleteEntries;
    public int CheckedSegments, ChangedSegments, DuplicateRecords;
    public long Frames, N_plain, Z_zlib, E_marked_encrypted, Other, MixedEntries, EntriesWithE;
    public Dictionary<string,int> Issues = new Dictionary<string,int>();
    public Dictionary<string,string> FirstRecordByBucket = new Dictionary<string,string>();
    public Dictionary<string,int> FirstRecordModes = new Dictionary<string,int>();
    private struct Entry {
        public int Index, Pos, Bucket, Segment;
        public long Start, Span;
    }
    private readonly List<byte[]> tables = new List<byte[]>();
    private readonly SortedDictionary<int,List<Entry>> groups = new SortedDictionary<int,List<Entry>>();
    private readonly byte[] head = new byte[42], desc = new byte[24*65536];
    private readonly int[] lengths = new int[65536];
    private const int MaxRecords = 4194304;
    private const long MaxModes = 16000000;
    private static void Count(Dictionary<string,int> d,string key) {
        int old; d.TryGetValue(key,out old); d[key]=old+1;
    }
    private static bool Read(Stream f,byte[] b,int count) {
        int pos=0;
        while(pos<count) {
            int n=f.Read(b,pos,count-pos); if(n<1) return false; pos+=n;
        }
        return true;
    }
    private static uint LE(byte[] b,int i) {return BitConverter.ToUInt32(b,i);}
    private static uint BE(byte[] b,int i) {
        return ((uint)b[i]<<24)|((uint)b[i+1]<<16)|((uint)b[i+2]<<8)|b[i+3];
    }
    private static string Bucket(int n){return n.ToString("X2",CultureInfo.InvariantCulture);}
    private void Skip(int bucket,string reason) {
        IndexesSkipped++; Count(Issues,reason); FirstRecordByBucket[Bucket(bucket)]=reason;
    }
    private static FileStream Open(string path) {
        return new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete,4096,FileOptions.RandomAccess);
    }
    private void Index(string path) {
        int bucket=Convert.ToInt32(Path.GetFileName(path).Substring(0,2),16);
        byte[] b;
        try {
            using(var f=Open(path)) {
                if(!Read(f,head,40)) {Skip(bucket,"shortIndex");return;}
                if(LE(head,0)!=16 || head[8]!=7 || head[9]!=0 || head[10]!=bucket ||
                   head[11]!=0 || head[12]!=4 || head[13]!=5 || head[14]!=9 || head[15]!=30) {
                    Skip(bucket,"otherIndex");return;
                }
                uint size=LE(head,32);
                if(size%18!=0 || 40L+size>f.Length){Skip(bucket,"badIndexLength");return;}
                if(size==0){Skip(bucket,"emptyIndex");return;}
                if(size/18>MaxRecords-Records){Skip(bucket,"indexLimit");return;}
                b=new byte[(int)size];
                if(!Read(f,b,b.Length)){Skip(bucket,"shortIndex");return;}
            }
        } catch(IOException) {Skip(bucket,"indexIO");return;}
          catch(UnauthorizedAccessException) {Skip(bucket,"indexAccess");return;}
        int id=tables.Count; tables.Add(b); IndexesRead++;
        for(int p=0;p<b.Length;p+=18) {
            long loc=((long)b[p+9]<<32)|BE(b,p+10);
            Entry e=new Entry{Index=id,Pos=p,Bucket=bucket,Segment=(int)(loc>>30),Start=loc&1073741823L,Span=LE(b,p+14)};
            List<Entry> list;
            if(!groups.TryGetValue(e.Segment,out list)) {
                list=new List<Entry>();groups.Add(e.Segment,list);
            }
            list.Add(e); Records++;
        }
    }
    private static string Mode(int c) {
        if(c==69)return "E_marked_encrypted";
        if(c==90)return "Z_zlib";
        if(c==78)return "N_plain";
        return "otherMode";
    }
    private void Finish(Entry e,string reason,string first) {
        if(reason!=null) {Count(Issues,reason); IncompleteEntries++;}
        else CompleteEntries++;
        if(e.Pos==0) {
            string value=reason??first;
            FirstRecordByBucket[Bucket(e.Bucket)]=value;
            Count(FirstRecordModes,value);
        }
    }
    private void Inspect(FileStream f,Entry e,long fileBytes) {
        if(e.Span==0) {Finish(e,"zeroSpan",null);return;}
        if(e.Span<39) {Finish(e,"belowMinimum39",null);return;}
        if(e.Start>=fileBytes) {Finish(e,"startOutsideSegment",null);return;}
        if(e.Start+e.Span>fileBytes) {Finish(e,"endOutsideSegment",null);return;}
        f.Position=e.Start;
        if(!Read(f,head,38)) {Finish(e,"shortBlock",null);return;}
        if(LE(head,16)!=e.Span){Finish(e,"spanMismatch",null);return;}
        byte[] table=tables[e.Index];
        for(int k=0;k<9;k++) if(head[15-k]!=table[e.Pos+k]) {Finish(e,"indexMismatch",null);return;}
        if(head[30]!=66 || head[31]!=76 || head[32]!=84 || head[33]!=69) {Finish(e,"otherContainer",null);return;}
        long size=BE(head,34), pos=e.Start+38;
        int count=1;
        lengths[0]=0;
        if(size>0) {
            if(size<36 || size+30>=e.Span || !Read(f,head,4)) {Finish(e,"badFrameHeader",null);return;}
            count=(head[1]<<16)|(head[2]<<8)|head[3];
            if(head[0]!=15 || count<1 || 12L+24L*count!=size) {Finish(e,"otherFrameHeader",null);return;}
            if(count>lengths.Length) {Finish(e,"frameCountLimit",null);return;}
            if(!Read(f,desc,count*24)) {Finish(e,"shortFrameTable",null);return;}
            long total=30+size;
            for(int k=0;k<count;k++) {
                uint len=BE(desc,24*k);
                if(len==0 || len>Int32.MaxValue || (total+=len)>e.Span) {Finish(e,"badFrameSizes",null);return;}
                lengths[k]=(int)len;
            }
            if(total!=e.Span){Finish(e,"frameTotalMismatch",null);return;}
            pos=e.Start+30+size;
        }
        if(Frames+count>MaxModes){Finish(e,"modeLimit",null);return;}
        int n=0,z=0,enc=0,other=0,first=-1;
        for(int i=0;i<count;i++) {
            if(f.Position!=pos)f.Position=pos;
            int c=f.ReadByte(); if(c<0) {Finish(e,"missingMode",null);return;}
            if(i==0)first=c;
            if(c==78)n++;else if(c==90)z++;else if(c==69)enc++;else other++;
            pos+=lengths[i];
        }
        Frames+=count;N_plain+=n;Z_zlib+=z;E_marked_encrypted+=enc;Other+=other;
        if(enc>0)EntriesWithE++;
        if((n>0?1:0)+(z>0?1:0)+(enc>0?1:0)+(other>0?1:0)>1)MixedEntries++;
        Finish(e,null,Mode(first));
    }
    public static WpsArchiveAudit3 Run(string dir,string[] files) {
        WpsArchiveAudit3 a=new WpsArchiveAudit3();
        foreach(string p in files)a.Index(p);
        int group=0;
        foreach(var kv in a.groups) {
            int seg=kv.Key;List<Entry> list=kv.Value;
            string path=Path.Combine(dir,"data."+seg.ToString("000",CultureInfo.InvariantCulture));
            group++;
            Console.WriteLine("Archivgruppe {0}/{1}   ({2} Eintraege)",group,a.groups.Count,list.Count);
            list.Sort(delegate(Entry x, Entry y) {return x.Start.CompareTo(y.Start);});
            FileStream f;
            try {f=Open(path);}
            catch(FileNotFoundException) {foreach(var e in list)a.Finish(e,"missingSegment",null);continue;}
            catch(IOException) {foreach(var e in list)a.Finish(e,"segmentIO",null);continue;}
            catch(UnauthorizedAccessException) {foreach(var e in list)a.Finish(e,"segmentAccess",null);continue;}
            using(f) {
                var stamp=File.GetLastWriteTimeUtc(path);long len=f.Length;
                a.CheckedSegments++;long prev=-1;
                foreach(var e in list) {
                    if(e.Start==prev)a.DuplicateRecords++;
                    prev=e.Start;
                    try {a.Inspect(f,e,len);}
                    catch(IOException){a.Finish(e,"recordIO",null);}
                    catch(UnauthorizedAccessException){a.Finish(e,"recordAccess",null);}
                }
                if(f.Length!=len || stamp!=File.GetLastWriteTimeUtc(path))a.ChangedSegments++;
            }
        }
        if(a.CompleteEntries+a.IncompleteEntries!=a.Records || a.N_plain+a.Z_zlib+a.E_marked_encrypted+a.Other!=a.Frames)throw new InvalidDataException();
        return a;
    }
}
'@
function Read-Builds([string]$path) {
    if (![IO.File]::Exists($path)) {return}
    $f=[IO.File]::Open($path,'Open','Read','ReadWrite')
    try {
        if ($f.Length -gt 1048576) { throw 'oversize' }
        $b=New-Object byte[] ([int]$f.Length)
        if ($f.Read($b,0,$b.Length) -ne $b.Length) {throw 'short'}
        $lines=[Text.Encoding]::UTF8.GetString($b).TrimStart([char]65279) -split '\r?\n'
        $cols=@($lines[0].Split('|') | ForEach-Object {$_.Split('!')[0]})
        $iv=[array]::IndexOf($cols,'Version')
        $ia=[array]::IndexOf($cols,'Active')
        $ip=[array]::IndexOf($cols,'Product')
        if ($iv -lt 0 -or $ia -lt 0 -or [array]::LastIndexOf($cols,'Version') -ne $iv -or [array]::LastIndexOf($cols,'Active') -ne $ia -or [array]::LastIndexOf($cols,'Product') -ne $ip) {throw 'badHeader'}
        $n=0
        for ($i=1;$i -lt $lines.Length;$i++) {
            if (!$lines[$i]) {continue}
            $fields=$lines[$i].Split('|')
            if ($fields.Length -ne $cols.Length -or $fields[$ia] -notmatch '^[01]$') {throw 'badRow'}
            $v=$fields[$iv]
            if ($v -notmatch '^[0-9]{1,9}(\.[0-9]{1,9}){3}$') { $v='unknown' }
            $product='unspecified'
            if ($ip -ge 0) {
                $product='other'
                if ($fields[$ip] -cin @('wow','wow_classic','wow_classic_era','wow_classic_anniversary','wowf','wowt','wow_beta','wow_classic_ptr','wow_classic_era_ptr')) {$product=$fields[$ip]}
            }
            if (++$n -gt 256) {throw 'tooManyRows'}
            [pscustomobject]@{version=$v; active=($fields[$ia] -eq '1'); product=$product}
        }
    } finally {$f.Dispose()}
}
function Read-Flavor([string]$path) {
    if (![IO.File]::Exists($path)) {return 'missing'}
    try {
        $stream=[IO.File]::Open($path,'Open','Read','ReadWrite')
        try {
            if ($stream.Length -gt 256) {return 'invalid'}
            $b=New-Object byte[] ([int]$stream.Length)
            if ($stream.Read($b,0,$b.Length) -ne $b.Length) {return 'invalid'}
            $text=[Text.Encoding]::UTF8.GetString($b).TrimStart([char]65279)
            if ($text -cmatch '\AProduct Flavor!STRING:0\r?\n([a-z0-9_]+)[\r\n]*\z') {
                if ($Matches[1] -cin @('wowf','wow_classic_era','wow_classic','wow_classic_anniversary','wow')) { return $Matches[1] }
                return 'other'
            }
            return 'invalid'
        } finally { $stream.Dispose() }
    } catch {return 'invalid'}
}
function Test-Listed($manifest,[string]$product,[string]$version) {
    $builds=@($manifest.rows | Where-Object { $_.active -and $_.product -ceq $product } | ForEach-Object { $_.version } | Sort-Object -Unique)
    return ($builds.Count -eq 1 -and $builds[0] -ceq $version)
}
function Get-VersionLabel([string]$file) {
    if (![IO.File]::Exists($file)) {return 'missing'}
    try {
        $v=[Diagnostics.FileVersionInfo]::GetVersionInfo($file).FileVersion
        if ($v -match '^[0-9]{1,9}(\.[0-9]{1,9}){3}$') {return $v}
    } catch {}
    return 'unavailable'
}
function Inspect-Manifest([string]$path) {
    if (![IO.File]::Exists($path)) {return [pscustomobject]@{state='missing';rows=@()}}
    try {
        $rows=@(Read-Builds $path)
        return [pscustomobject]@{state='read';rows=$rows}
    } catch {return [pscustomobject]@{state='unreadableOrMalformed';rows=@()}}
}
$outdir=[IO.Path]::GetDirectoryName($env:WPS_SELF)
$path=$env:WPS_INPUT
$windowsHost=([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT)
if (!$path) {
    if ($windowsHost) {
        try {
            Add-Type -AssemblyName System.Windows.Forms
            $dialog=New-Object System.Windows.Forms.FolderBrowserDialog
            try {
                $dialog.Description='World of Warcraft oder den Ordner mit der Spiel-EXE auswaehlen'
                $dialog.ShowNewFolderButton=$false
                if ($dialog.ShowDialog() -ne [Windows.Forms.DialogResult]::OK) {
                    Write-Host 'Abgebrochen. Kein Bericht erstellt.'
                    exit 0
                }
                $path=$dialog.SelectedPath
            } finally {$dialog.Dispose()}
        } catch {
            Write-Host 'Bitte die Spiel-EXE oder den WoW-Ordner auf die BAT ziehen.'
            exit 1
        }
    } else {$path=$outdir}
}
$summary=[ordered]@{
    format='WoWPS-DataCheck-3.1'
    status='inputMissingOrInaccessible'
    inputType='folder'
    dataFound=$false
    dataLocation='notFound'
    manifestFound=$false
    activeVersions=@()
    classicExePresent=$false
    foreverExePresent=$false
}
try {
    if ([IO.File]::Exists($path)) {
        $summary.inputType=switch ([IO.Path]::GetFileName($path)) {
            'WowClassic.exe' {'WowClassic.exe'}
            'Wow.exe' {'Wow.exe'}
            default {'file'}
        }
        $path=[IO.Path]::GetDirectoryName($path)
    }
    $item=Get-Item -LiteralPath $path -Force
    if (!$item.PSIsContainer) {throw 'Invalid folder'}
    if ($item.Name -ieq 'Data' -and $item.Parent) {
        if ($item.Parent.Name -ieq 'Data' -and $item.Parent.Parent) {$item=$item.Parent}
        $item=$item.Parent
    }
    $first=$item
    $summary.status='dataMissingOrInaccessible'
    $fallback=$null
    $root=$first.FullName
    for ($i=0;$i -le 4 -and $null -ne $item;$i++) {
        $here=$item.FullName
        $main=[IO.File]::Exists([IO.Path]::Combine($here,'.build.info'))
        if ($main -and !$fallback) {$fallback=$here}
        $candidate=[IO.Path]::Combine($here,'Data')
        if ([IO.Directory]::Exists($candidate)) {
            $strong=($main -or $item.Name -ieq 'World of Warcraft' -or
                [IO.File]::Exists([IO.Path]::Combine($candidate,'data','data.000')) -or
                [IO.Directory]::Exists([IO.Path]::Combine($candidate,'config')) -or
                [IO.Directory]::Exists([IO.Path]::Combine($here,'_classic_era_')) -or
                [IO.Directory]::Exists([IO.Path]::Combine($here,'_classic_')) -or
                [IO.Directory]::Exists([IO.Path]::Combine($here,'_forever_')))
            if ($i -eq 0 -or $strong) {
                $root=$here
                $summary.dataLocation=if ($i -eq 0) {'selectedFolder'} else {"parentLevel$i"}
                $summary.dataFound=$true
                break
            }
        }
        if ($main -and $item.Name -notin @('_forever_','_classic_era_','_classic_','_retail_')) {break}
        $item=$item.Parent
    }
    if (!$summary.dataFound -and $fallback) {$root=$fallback}
    foreach ($check in @($first.FullName,$root)) {
        if ([IO.File]::Exists([IO.Path]::Combine($check,'WowClassic.exe')) -or
            [IO.File]::Exists([IO.Path]::Combine($check,'_classic_era_','WowClassic.exe')) -or
            [IO.File]::Exists([IO.Path]::Combine($check,'_classic_','WowClassic.exe'))) {
            $summary.classicExePresent=$true
        }
        if ([IO.File]::Exists([IO.Path]::Combine($check,'_forever_','Wow.exe')) -or
            ([IO.Path]::GetFileName($check) -ieq '_forever_' -and [IO.File]::Exists([IO.Path]::Combine($check,'Wow.exe')))) {
            $summary.foreverExePresent=$true
        }
    }
    $dir=[IO.Path]::Combine($root,'Data')
    $local=[IO.Path]::Combine($dir,'data')
    $info=[IO.Path]::Combine($root,'.build.info')
    if (![IO.File]::Exists($info)) {$info=[IO.Path]::Combine($dir,'.build.info')}
    $summary.manifestFound=[IO.File]::Exists($info)
    $primary=Inspect-Manifest $info
    $summary.buildInfo=$primary
    $summary.activeVersions=@($primary.rows | Where-Object {$_.active} | ForEach-Object {$_.version} | Sort-Object -Unique)
    $summary.inactiveVersions=@($primary.rows | Where-Object {!$_.active} | ForEach-Object {$_.version} | Sort-Object -Unique)
    $summary.classic71313Listed=Test-Listed $primary 'wow_classic_era' '1.15.9.71313'
    $summary.classic70576Listed=Test-Listed $primary 'wow_classic_era' '1.15.9.70576'
    $summary.forever71619Listed=Test-Listed $primary 'wowf' '1.60.1.71619'
    $summary.forever70862Listed=Test-Listed $primary 'wowf' '1.60.1.70862'
    $summary.clients=[ordered]@{}
    foreach ($edition in @('_forever_','_classic_era_','_classic_','_retail_')) {
        $sub=[IO.Path]::Combine($root,$edition)
        if (![IO.Directory]::Exists($sub)) { continue }
        $exe=if ($edition -match '^_classic') {'WowClassic.exe'} else {'Wow.exe'}
        $summary.clients[$edition]=[ordered]@{
            flavor=Read-Flavor ([IO.Path]::Combine($sub,'.flavor.info'))
            exeVersion=Get-VersionLabel ([IO.Path]::Combine($sub,$exe))
            ownManifest=Inspect-Manifest ([IO.Path]::Combine($sub,'.build.info'))
        }
    }
    if ($summary.dataFound) {
        $summary.status='dataReadIncomplete'
        Write-Host "Data gefunden in $dir"
        $mpq=0
        foreach ($p in [IO.Directory]::EnumerateFiles($dir,'*')) {if ([IO.Path]::GetExtension($p) -ieq '.mpq') {$mpq++}}
        $latest=@{}
        $segments=0
        $indexes=0
        $sizes=0L
        if ([IO.Directory]::Exists($local)) {
            foreach ($p in [IO.Directory]::EnumerateFiles($local,'*')) {
                $n=[IO.Path]::GetFileName($p)
                if ($n -match '^data\.[0-9]{3,4}$') {
                    $segments++
                    $sizes+=(Get-Item -LiteralPath $p -Force).Length
                } elseif ($n -match '^0[0-9A-Fa-f]{9}\.idx$') {
                    $indexes++
                    $bucket=$n.Substring(0,2)
                    if (!$latest.ContainsKey($bucket) -or $n -gt [IO.Path]::GetFileName($latest[$bucket])) {$latest[$bucket]=$p}
                }
            }
        }
        $summary.dataSegments=$segments
        $summary.segmentBytes=$sizes
        $summary.mpqFilesTopLevel=$mpq
        $summary.localIndexFiles=$indexes
        $summary.configDirectory=[IO.Directory]::Exists([IO.Path]::Combine($dir,'config'))
        $summary.indicesDirectory=[IO.Directory]::Exists([IO.Path]::Combine($dir,'indices'))
        $summary.status=if ($segments -or $mpq) {'archivesDetected'} else {'noArchiveSegmentsFound'}
        if ($latest.Count -gt 0) {
            Write-Host 'Lese lokale Index- und Blockkoepfe. Das kann je nach Laufwerk einige Minuten dauern.'
            try {
                Add-Type -TypeDefinition $auditSource -Language CSharp -ErrorAction Stop
                $summary.archiveAudit=[WpsArchiveAudit3]::Run($local,[string[]]@($latest.Values))
                $audit=$summary.archiveAudit
                $summary.all16LocalIndexesRead=($audit.IndexesRead -eq 16 -and $audit.IndexesSkipped -eq 0)
                $summary.allIndexedEntriesChecked=($summary.all16LocalIndexesRead -and $audit.IncompleteEntries -eq 0 -and $audit.ChangedSegments -eq 0)
                Write-Host ("Gepruefte Eintraege {0} von {1}, E-Markierungen {2}" -f $audit.CompleteEntries,$audit.Records,$audit.E_marked_encrypted)
            } catch {
                $summary.status='archiveAuditUnavailable'
                Write-Host 'Erweiterte Archivpruefung nicht verfuegbar. Der Bericht mit Installationsdaten wird trotzdem gespeichert.'
            }
        }
    }
} catch {
    Write-Host 'Ordner oder Dateien konnten nicht vollstaendig gelesen werden.'
}
switch ($summary.status) {
    'dataMissingOrInaccessible' {Write-Host 'Kein lesbarer Data-Ordner gefunden. Bitte den WoW-Hauptordner in Battle.net pruefen.'}
    'inputMissingOrInaccessible' {Write-Host 'Bitte den Installationsordner oder die Spiel-EXE direkt auf die BAT ziehen.'}
    'noArchiveSegmentsFound' {Write-Host 'Der Data-Ordner ist vorhanden, aber es wurden keine Archivsegmente erkannt.'}
}
$filename='WoWPS_Check_v3_1_'+(Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'.json'
$json=$summary | ConvertTo-Json -Depth 8
$bytes=[Text.Encoding]::UTF8.GetBytes($json)
$written=$null
foreach ($base in @($outdir,[Environment]::GetFolderPath([Environment+SpecialFolder]::DesktopDirectory),[IO.Path]::GetTempPath())) {
    if (!$base -or ![IO.Directory]::Exists($base)) {continue}
    try {
        $target=[IO.Path]::Combine($base,$filename)
        $writer=[IO.File]::Open($target,'CreateNew','Write','None')
        try {$writer.Write($bytes,0,$bytes.Length)} finally {$writer.Dispose()}
        $written=$target
        break
    } catch {continue}
}
if (!$written) {Write-Host 'Kein Schreibzugriff. Bitte die BAT in einen beschreibbaren Ordner legen.'; exit 1}
Write-Host ''
Write-Host "Bericht gespeichert unter $written" -ForegroundColor Green
Write-Host 'Der Bericht enthaelt keine lokalen Pfade. Es wurde nichts hochgeladen.'
if ($windowsHost) {
    try {
        $explorer=[IO.Path]::Combine([Environment]::GetFolderPath([Environment+SpecialFolder]::Windows),'explorer.exe')
        Start-Process -FilePath $explorer -ArgumentList ('/select,"'+$written+'"') -ErrorAction Stop
    } catch {Write-Host 'Bitte den oben angegebenen Speicherort manuell oeffnen.'}
}
exit 0
