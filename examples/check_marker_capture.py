"""Test the iOS screenshot checker against actual guest pixels, not a simulator.

The 16x9 PPM inputs come from the executed original homebrew. The device-sized
background and proof-shaped dictionaries are synthetic negative controls.
"""
from pathlib import Path
import sys,tempfile
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ios'))
from verify_marker_screenshot import expect,verify,require_proof

def reject(fn):
    try:fn()
    except ValueError:return
    raise AssertionError('malformed offline control unexpectedly passed')

def main():
    native=Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as temp:
        png=Path(temp)/'projection.png'
        for step in range(1,7):
            frame=Image.open(native/f'marker-a-{step}.ppm').convert('RGB')
            assert frame.size==(16,9)
            assert all(frame.getpixel((x,y))==expect(step,x,y) for y in range(9) for x in range(16))
            card=Image.new('RGB',(414,896),(9,11,18))
            card.paste(frame.resize((384,216),Image.Resampling.NEAREST),(15,150))
            card.save(png)
            verify(png,step)
            if step==5:reject(lambda:verify(png,4)) # release really changes screenshot
    # These fake records never enter the Simulator harness or its evidence folder.
    record={'environment':'iOS Simulator','renderer':'Metal','app_pid':4242,'step':7,
            'input':0x8080,'result':42,'failure':0,'guest_open':False,'scanout_valid':False,
            'flip_pending':False,'flip_status_reads':0,'flip_status_resets':0,
            'id':0,'flips':0,'drains':0,'clears':0,'clear_pixels':0,'queue_get':0,'palette_bytes':12}
    require_proof(record,7,4242,'Metal')
    for field,value in [('environment','Linux'),('renderer','UIKit'),('app_pid',4243),('result',41),
                        ('guest_open',True),('scanout_valid',True),('palette_bytes',8)]:
        reject(lambda:require_proof({**record,field:value},7,4242,'Metal'))
    print('Linux offline checks: actual homebrew pixels in six synthetic screenshot layouts; stale and mismatched evidence rejected.')

if __name__=='__main__':main()
