"""Test screenshot oracle against real guest pixels on hosts without an Apple SDK.

The surrounding device-shaped canvas is only a synthetic layout fixture.
An actual simulator screenshot still requires the separate iOS test.
"""
from pathlib import Path
import json,sys,tempfile
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"ios"))
from verify_scanout_screenshot import expect,verify
from check_scanout_sequence import check

def main():
    inputs=Path(sys.argv[1]); prev=None
    with tempfile.TemporaryDirectory() as d:
        png=Path(d)/'projection.png'
        for flip in range(1,9):
            im=Image.open(inputs/f'flip-{flip}.ppm').convert('RGB')
            assert im.size==(16,9)
            assert all(im.getpixel((x,y))==expect(flip,x,y) for y in range(9) for x in range(16))
            if prev:
                assert im.tobytes()!=prev.tobytes()
            if flip==8:
                diff=[(x,y) for y in range(9) for x in range(16) if im.getpixel((x,y))!=prev.getpixel((x,y))]
                assert diff==[(7,3)],diff
            screen=Image.new('RGB',(414,896),(0,0,0))
            screen.paste(im.resize((384,216),Image.Resampling.NEAREST),(15,110))
            screen.save(png)
            verify(png,flip)
            if flip==8:
                try:verify(png,7)
                except ValueError as e:assert 'texel 7,3' in str(e),e
                else:raise AssertionError('stale flip 7 accepted as flip 8')
            prev=im
    rows=[json.loads((inputs/f'scanout-proof-{k}.json').read_text()) for k in range(2,9)]
    pid=rows[0]['app_pid'];check(rows,pid,'linux-host-probe')
    for field,value in [('app_pid',pid+1),('texture_samples',42),('display_flips',7),('local_texture_draws',1),('execution_environment','iOS Simulator')]:
        changed=[dict(p) for p in rows];changed[-1][field]=value
        try:check(changed,pid,'linux-host-probe')
        except ValueError as e:assert field in str(e),e
        else:raise AssertionError(f'accepted invalid proof: {field}')
    print('Verified 8 actual guest PPMs and synthetic screenshot projections, including the one-pixel difference.')

if __name__=='__main__':main()
