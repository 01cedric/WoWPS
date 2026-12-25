#!/usr/bin/env python3
"""Run the shipped three-stage pipeline against synthetic geometry at both scales."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[2]
adapter=root/'tools/tests/run_volumetric_pairing_tests.py'
env={'__file__':str(adapter)}
exec(compile(adapter.read_text().split("out=root/'build-test-results/paired-denoise'")[0],str(adapter),'exec'),env)
code=env['preamble']+env['source']+env['checks'].split('int main(')[0]+r"""
int main() {
 v.inverseRelativeViewProjection=mat4(1);v.inverseRelativeViewProjection[2][3]=-.99f;
 v.lightMatrix=mat4(.005f);v.lightMatrix[3][3]=1;v.lightMatrix[3][2]=.1f;
 v.nearLightMatrix=v.lightMatrix;
 v.camera=vec4(0,0,0,1);v.sunColor=vec4(1,.65f,.3f,0);v.sunDirection=vec4(0,0,1,2);
 v.parameters=vec4(160,.002f,8,.9f);v.fogParameters=vec4(0,0,0,160);
 unsigned checked=0;
 for(int factor:{2,4}){
  v.sunDirection.w=float(factor);
  v.parameters.z=factor==4?8:12;
  for(int slope=0;slope<=2;++slope){
   extent(67,49);
   for(int y=0;y<49;++y) for(int x=0;x<67;++x)
    depths[y*67+x]=encode(1.f/(.05f-.0002f*x*slope-.0001f*y*slope));
   generate();fullResolve();
   for(int y=0;y<49;++y)for(int x=0;x<67;++x){
    linearFetches=0;
    TexCoord=(vec2(x,y)+.5f)/vec2(sceneExtent);composite();
    check(linearFetches<=unsigned(factor==4?6:15),"radiance sampling budget");
    check(outColor.r>0 && outColor.r<1 && !any(isnan(vec3(outColor))),"no missing cells on projected plane");
    ++checked;
   }
  }
  for(int offset=12;offset<21;++offset){
   extent(35,23);closedShadow=true;
   for(int y=0;y<23;++y)for(int x=0;x<35;++x)depths[y*35+x]=encode((x<offset||x==offset+4)?4:80);
   generate();
   for(int y=0;y<volumeExtent.y;++y)for(int x=0;x<volumeExtent.x;++x){
    const int sx=min(x*factor+factor/2,34);
    samples[y*volumeExtent.x+x]=vec4((sx<offset||sx==offset+4)?0.f:10.f,0,0,1);
   }
   fullResolve();
   for(int y=0;y<23;++y)for(int x=0;x<35;++x) {
    if(x<offset||x==offset+4)check(length(filtered(x,y))==0.f,"sky leaks across moving silhouette");
    if(x>offset+10)check(filtered(x,y).r>1.f,"unobstructed light missing");
    ++checked;
   }
   closedShadow=false;
  }
  for(int mode:{0,1,2}){
   extent(41,29);shadowPattern=5;v.camera.x=mode==0?0:mode==1?98:110;
   v.nearLightMatrix[0][0]=.01f;generate();fullResolve();
   const auto value=filtered(20,14).r;
   if(mode==0)check(value==0,"near blocker lost");
   if(mode==2)check(value>0,"distant light lost");
   check(std::isfinite(value),"invalid cascade blend");
  }
  v.camera.x=0;shadowPattern=0;v.nearLightMatrix=v.lightMatrix;
 }
 printf("PASS %u shader fixture pixels, projected planes, moving doors, 1px silhouettes, near/far shadows and read budget\n",checked);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'world.cpp';src.write_text(code)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(root/'extern/glm'),str(src),'-o',str(src.with_suffix(''))],check=True)
    subprocess.run([str(src.with_suffix(''))],check=True)
