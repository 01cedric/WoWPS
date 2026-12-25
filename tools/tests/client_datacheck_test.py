from pathlib import Path
import os,sys,tempfile,hashlib,struct,json,subprocess as sp,shutil,collections
base=Path(__file__).resolve().parents[1]/'forever/WoWPS_Datencheck.bat'
cmd=base.read_text().splitlines()[5].split('-Command "',1)[1][:-1]
def run(path,batch=base):
 s=sp.run([os.environ.get('PWSH','pwsh'),'-NoProfile','-NonInteractive','-Command',cmd],env={**os.environ,'WPS_INPUT':str(path),'WPS_SELF':str(batch)},capture_output=True,timeout=50)
 assert not s.returncode,(s.stdout[:400],s.stderr[:400])
 p,=batch.parent.glob('WoWPS_Check_v3*.json')
 raw=p.read_text()
 assert 'SECRET' not in raw and 'Bob' not in raw and str(path) not in raw
 p.unlink()
 j=json.loads(raw);assert j['format']=='WoWPS-DataCheck-3.1' and j['status'] not in ('dataReadIncomplete','archiveAuditUnavailable'),j
 return j
def snapshots(root):return {p:hashlib.sha256(p.read_bytes()).hexdigest() for p in root.rglob('*') if p.is_file()}
def make(i,series,seg):
 h=bytearray(40);h[0]=16;h[8:16]=bytes([7,0,i,0,4,5,9,30]);struct.pack_into('<I',h,32,len(series)*18)
 for idx,modes in enumerate(series):
  record=bytearray(18);key=bytes([i])+idx.to_bytes(8,'big');record[:9]=key
  entry=bytearray(30);entry[7:16]=key[::-1]
  hdr=12+24*len(modes) if len(modes)>1 else 0
  entry+=b'BLTE'+struct.pack('>I',hdr)
  if hdr:entry+=b'\x0f'+len(modes).to_bytes(3,'big')+(struct.pack('>II',7,1)+bytes(16))*len(modes)
  for c in modes:entry+=bytes([c])+b'SECRET'
  struct.pack_into('<I',entry,16,len(entry))
  loc=(45<<30)+len(seg);span=len(entry)
  if modes==b'0':span=0
  if modes==b'1':span=37
  if modes==b'2':loc=(45<<30)+2**29
  if modes==b'3':span=2**29
  if modes==b'4':entry[9]^=2
  if modes==b'5':entry[17]^=3
  if modes==b'6':entry[30]=0
  if modes==b'7':loc=(43<<30)
  if modes==b'89':entry[42:46]=bytes(4)
  record[9:14]=loc.to_bytes(5,'big')
  struct.pack_into('<I',record,14,span)
  h+=record;seg+=entry
 return h
with tempfile.TemporaryDirectory() as d:
 root=Path(d)
 bat=root/'Test [check] & 4! B.bat';shutil.copyfile(base,bat)
 dr=root/"Bob's [WoW] & !";data=dr/'Data';local=data/'data';local.mkdir(parents=True)
 fore=dr/'_forever_'/'Wow.exe';classic=dr/'_classic_era_'/'WowClassic.exe'
 for f in [fore,classic]:f.parent.mkdir();f.write_bytes(b'just test')
 for f,sku in [(fore,'wowf'),(classic,'wow_classic_era')]:
  (f.parent/'.flavor.info').write_bytes(('Product Flavor!STRING:0\r\n'+sku+'\r\n').encode())
 info=dr/'.build.info'
 info.write_bytes(b'\xef\xbb\xbfVersion!STRING:0|Product!STRING:0|Active!DEC:1|Build Key!HEX:16\r\n1.15.9.71313|wow_classic_era|1|SECRET\r\n1.60.1.71619|wowf|0|SECRET')
 (fore.parent/'.build.info').write_text('Active|Version\n1|1.60.1.71619\n')
 (local/'0000000001.idx').write_bytes(b'obsolete')
 def prepare(extra=False,large=False):
  segment=bytearray()
  for i,m in enumerate([b'Z']*12+[b'N']*2+[b'1',b'3']):
   seq=[m,b'NZE',b'Z',b'N',b'U']
   if large:seq=[b'Z']*5000
   if not extra and not large and i>=14:seq[0]=b'N'
   if extra and i==0:seq+=[b'0',b'2',b'4',b'5',b'6',b'7',b'89']
   (local/('%02X00000002.idx'%i)).write_bytes(make(i,seq,segment))
  (local/'data.045').write_bytes(segment)
 prepare(True); h=snapshots(dr)
 for path in (fore,classic,dr):
  j=run(path,bat);a=j['archiveAudit']
  assert a['IndexesRead']==16 and a['Records']==87 and a['CompleteEntries']==78 and a['IncompleteEntries']==9,a
  assert a['Frames']==110 and a['EntriesWithE']==16 and a['E_marked_encrypted']==16 and a['MixedEntries']==16,a
  assert a['FirstRecordModes']=={'Z_zlib':12,'N_plain':2,'belowMinimum39':1,'endOutsideSegment':1},a
  assert a['Issues']=={n:1 for n in ['zeroSpan','belowMinimum39','startOutsideSegment','endOutsideSegment','indexMismatch','spanMismatch','otherContainer','missingSegment','badFrameSizes']},a
  assert j['activeVersions']==['1.15.9.71313'] and j['inactiveVersions']==['1.60.1.71619']
  assert j['clients']['_forever_']['ownManifest']['rows'][0]['version']=='1.60.1.71619'
  assert j['classic71313Listed'] and not j['forever71619Listed']
  assert j['clients']['_forever_']['flavor']=='wowf' and j['clients']['_classic_era_']['flavor']=='wow_classic_era'
  assert j['classicExePresent'] and j['foreverExePresent'] and not j['allIndexedEntriesChecked']
  print('PASS',j['inputType'],a['FirstRecordModes'],a['Frames'],'frames',flush=True)
 assert h==snapshots(dr)
 prepare()
 j=run(data,bat);assert j['allIndexedEntriesChecked'] and j['archiveAudit']['Frames']==112,j
 print('PASS complete latest generations, unchanged inputs, mixed frames, passive manifest, path privacy',flush=True)
 info.write_text('Product|Version|Active\nwowf|1.60.1.71619|1\nwow|1.15.9.71313|1')
 j=run(dr,bat)
 assert j['forever71619Listed'] and not j['classic71313Listed']
 info.write_text('Product|Version|Active\nwowf|1.60.1.71619|1\nwowf|1.60.1.70862|1')
 (fore.parent/'.flavor.info').write_text('SECRET')
 j=run(dr,bat)
 assert not j['forever71619Listed'] and j['clients']['_forever_']['flavor']=='invalid'
 print('PASS client products, flavors, unknown product and ambiguous build',flush=True)
 prepare(large=True);j=run(dr,bat)
 assert j['allIndexedEntriesChecked'] and j['archiveAudit']['Z_zlib']==80000,j
 print('PASS 80000 records',flush=True)
 (local/'0000000002.idx').write_bytes(b'')
 (local/'0100000002.idx').write_bytes(bytes(58))
 info.write_bytes(b'Invalid')
 j=run(local,bat);assert j['archiveAudit']['IndexesSkipped']==2 and j['buildInfo']['state']=='unreadableOrMalformed',j
 shutil.rmtree(data)
 assert run(fore,bat)['status']=='dataMissingOrInaccessible'
 print('PASS malformed indexes, missing Data, invalid manifest',flush=True)
