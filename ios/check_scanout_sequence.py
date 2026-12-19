"""Reject screenshots without the matching per-flip guest/queue evidence."""
from pathlib import Path
import json,sys
from scanout_assets import MANIFEST,verify

def check(rows,pid,environment,guest_sha256=None):
    if environment=='iOS Simulator' and not guest_sha256:
        raise ValueError('missing verified build identity for iOS Simulator')
    if len(rows)!=7:raise ValueError('expected proofs for flips 2 through 8')
    for n,p in enumerate(rows,2):
        expected_draws=max(0,n-4)
        first_clear=int(n>=3);second_clear=int(n==8);geometry=int(n>=4)
        # GET offsets are computed from the guest's literal method sequences.
        expected={
            'execution_environment':environment,'app_pid':pid,'left_guest_frame':1,'display_flips':n,
            'display_id':5 if n<=6 else 2,'first_display_id':2,
            'display_pitch':128 if n<=6 else 64,'public_gcm':True,'scanout_valid':True,
            'queue_drains':first_clear+geometry+expected_draws+second_clear,
            'queue_get':4096+80*first_clear+112*geometry+188*expected_draws+72*second_clear,
            'indices_fetched':0,'surface_clears':first_clear+second_clear,'clear_pixels':50*first_clear+second_clear,
            'surface_triangles':2*(geometry+expected_draws),'surface_fragments':12*geometry+32*expected_draws,
            'texture_draws':expected_draws,'texture_samples':32*expected_draws,'local_texture_draws':max(0,n-6)
        }
        if guest_sha256 is not None:
            expected['original_elf_sha256']=guest_sha256
        for key,want in expected.items():
            if p.get(key)!=want:raise ValueError(f'flip {n}, {key}: {p.get(key)} != {want}')

def main():
    out=Path(sys.argv[1]);pid=int(sys.argv[2]);elf=Path(sys.argv[3])
    rows=[json.loads((out/f'scanout-proof-{n}.json').read_text()) for n in range(2,9)]
    guest_sha256=verify(out/MANIFEST,elf)['guest_sha256']
    check(rows,pid,'iOS Simulator',guest_sha256)
    proof={'execution_environment':'iOS Simulator','app_pid':pid,'original_elf_sha256':guest_sha256,'flips':rows}
    (out/'scanout-sequence.json').write_text(json.dumps(proof,indent=2)+'\n')
    print('Verified eight same-process public flips, seven queue snapshots and two local texture draws.')

if __name__=='__main__':main()
