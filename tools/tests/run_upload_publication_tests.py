#!/usr/bin/env python3
"""Exercise actual batch finish: cross-queue resources cannot publish early."""
import ast
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
tree = ast.parse((root / 'tools/tests/upload_interruption_test.py').read_text())
prefix = next(ast.literal_eval(node.value) for node in tree.body
              if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'prefix' for t in node.targets))
prefix = prefix.replace('    unsigned waits=0;', '    bool failWait=false;unsigned waits=0;')
prefix = prefix.replace('++waits;inFlightBatches_.clear();',
                        '++waits;if(failWait){deviceLost_=true;return false;}inFlightBatches_.clear();')
source = (root / 'src/rendering/vk_context.cpp').read_text()
methods = source[source.index('void VkContext::beginUploadBatch()'):source.index('/// Opens the batch')]
methods += source[source.index('void VkContext::finishInterruptedUploadBatch()'):source.index('void VkContext::pollUploadBatches()')]
cases = r'''
int main(){
 const bool async=std::getenv("WOWEE_VK_ASYNC_UPLOAD_QUEUE")[0]=='1';
 for(bool dedicated:{false,true})for(bool synchronous:{false,true})for(bool fail:{false,true}){
  VkContext c;c.hasDedicatedTransfer_=dedicated;c.failWait=fail;
  c.seed();c.uploadBatchDepth_=1;
  bool threw=false;try{c.finishUploadBatch(synchronous);}catch(const std::runtime_error&){threw=true;}
  const bool mustWait=synchronous||(async&&dedicated);
  assert(c.waits==unsigned(mustWait));assert(threw==(mustWait&&fail));
  assert(!c.inUploadBatch_&&!c.uploadBatchDepth_&&!c.batchCmd_);
  assert(c.deviceLost_==(mustWait&&fail));
  // A failed completion retains submitted ownership; a normal same-queue
  // asynchronous return still has an in-flight batch, without a CPU wait.
  assert(c.inFlightBatches_.size()==unsigned(!mustWait||fail));
  if(!c.inFlightBatches_.empty()){
   const auto& b=c.inFlightBatches_[0];assert(b.stagingBuffers[0].buffer==11);
   assert(b.rawStaging[0].memory==31&&b.separateQueue==(async&&dedicated));
  }
 }
 puts("PASS production upload publication: queue choice, completion gate, same-queue async preserved, failed wait retains ownership and stops publication");
}
'''
with tempfile.TemporaryDirectory(prefix='wowps-upload-publication-') as temporary:
    directory = Path(temporary)
    cpp, executable = directory / 'test.cpp', directory / 'test'
    cpp.write_text(prefix + methods + cases)
    subprocess.run(shlex.split(os.environ.get('CXX', 'g++')) +
                   ['-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', str(cpp), '-o', str(executable)], check=True)
    for flag in ('0', '1'):
        subprocess.run([str(executable)], check=True, env={**os.environ, 'WOWEE_VK_ASYNC_UPLOAD_QUEUE': flag})
