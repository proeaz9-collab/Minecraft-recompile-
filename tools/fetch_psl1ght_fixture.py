"""Fetch only pinned, public ELF build inputs for an original source fixture."""
import argparse
import hashlib
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from urllib.request import urlopen

SDK='https://raw.githubusercontent.com/ps3dev/PSL1GHT/bc995bd131c0979335786cde7d0d91036bf44b61/'
GCC='https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-14.2.0/gcc/config/rs6000/'
FILES={
    'ppu/sprx/common/exports.S':'a67cd64a72b90247e5261a64d0cc7f9d845dd26ec27707672a56ae1301372c34',
    'ppu/sprx/libsysfs/config.h':'4a003fee25bf6a4d9caca40bd110a92e0a87d9130fbad7efc58da0209a6ec3e2',
    'ppu/sprx/libsysfs/exports.h':'f4601d50a47f559b0135007c2a6f55c8613aa2204cc6e7bb80ef74c1a932761c',
    'ppu/sprx/libio/config.h':'136122d54c75890528d8c29dd37d793467980d127c1bd5637f5daac332de449c',
    'ppu/sprx/libio/exports.h':'84747ad18eedacd5453713d274f26dbf79b0dd43064df95ab688f8a661d11011',
    'ppu/sprx/libgcm_sys/config.h':'e64b00c3887fdfe02e616e6edae769b8e3ea77ca82be9d2b7ef12dc89ffa5912',
    'ppu/sprx/libgcm_sys/exports.h':'decf46382359722025fabbfbd6b257c5f627ae9df45bad48ceef326931f66bca',
    'ppu/crt/lv2.ld':'ff1d621b6f48b1fc946c9938f37aca541eb50b1fc3d667506320aef9ea47f42e',
    'ppu/crt/crt0.S':'c5e86fb84a78611d8220cb34aac6ede44d8cc823169683294a4925f5d3651f6b',
    'ppu/crt/lv2-sprx.S':'a27c3b825db64c1ff4d0785a7993ec2120d73728700ba95b7f40a7745ff7296b',
    'tools/sprxlinker/linker.c':'4413998d8494f03aa88185249f6de1ca75a416eb43670319e74e378b5c0a8466',
    'ppc-asm.h':'8b11598ec57f6069a628f5d625614a49d500af78671f0642e84ff0691e76172f',
}
AUDIO_FILES={
    'ppu/sprx/libaudio/config.h':'547a9c225385e3b2794c06a230da3d676716138703983e3b585a426e0d5dc83c',
    'ppu/sprx/libaudio/exports.h':'6ea815374973dd3a9d73ec121217abf1bb2f3fffb02dca15c9d8f5451e646864',
}
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--audio',action='store_true')
    args=parser.parse_args()
    root=args.directory
    expected=FILES|AUDIO_FILES if args.audio else FILES
    def get(name):
        path=root/name
        if path.exists():data=path.read_bytes()
        else:
            url=(GCC if name=='ppc-asm.h' else SDK)+name
            for attempt in range(3):
                try:
                    with urlopen(url,timeout=20) as reply:data=reply.read(128*1024)
                    break
                except OSError:
                    if attempt==2:raise
        if hashlib.sha256(data).hexdigest()!=expected[name]:raise ValueError(f'upstream digest mismatch: {name}')
        if not path.exists():
            path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data)
    with ThreadPoolExecutor(max_workers=4) as ex:list(ex.map(get,expected))
if __name__=='__main__':main()
