#include "GuestBridge.h"
#include "SceneInputRoute.h"
#include "RSXScene.h"
#include <assert.h>
#if defined(EXPECT_ASSETS) || defined(EXPECT_QUEUE_FAULT) || defined(EXPECT_ASSET_REJECT)
#include <stdio.h>
int main(int argc,char **argv) {
#else
int main(void) {
#endif
    HBGuestEffects first={0};
    uint64_t result=1234;
#if defined(EXPECT_QUEUE_FAULT) || defined(EXPECT_ASSET_REJECT)
    assert(argc==2);
    FILE *fp=fopen(argv[1],"rb");assert(fp);
    uint8_t buf[8192];size_t n=fread(buf,1,sizeof buf,fp);assert(n>64 && feof(fp) && !fclose(fp));
    HBGuestMachine m={0};assert(cell_fs_mount(&m.files,"/app_home/cell-valley.mesh",buf,n));
    /* Negative profiles: reject an invalid asset before submission or a
     * malformed GPU command/index range before publishing the frame. */
    first.argb=123;first.scene.count=45;
#ifdef EXPECT_ASSET_REJECT
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_OK && result==UINT64_MAX && !first.has_scene && !first.has_clear);
#else
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_SYSCALL);
    assert(result==1234 && first.argb==123 && first.scene.count==45 && !first.has_clear && !first.has_scene);
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_SYSCALL);
#endif
    hb_machine_reset(&m);
#elif defined(EXPECT_SCENE_FAULT)
    assert(hb_guest_tick(10000,0,&result,&first)==PPU_SYSCALL);
    assert(result==1234 && !first.has_clear && !first.has_scene);
#elif defined(EXPECT_ASSETS)
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb"); assert(f);
    uint8_t bytes[8192];
    size_t n=fread(bytes,1,sizeof bytes,f); assert(feof(f) && n>64 && fclose(f)==0);
    HBGuestMachine m={0};
    /* Exactly the same ELF must not render without mounted bytes. */
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_OK);
    assert((uint32_t)result==UINT32_C(0x80010006) && !first.has_scene);
    assert(cell_fs_mount(&m.files,"/app_home/cell-valley.mesh",bytes,n-1));
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_OK && !first.has_scene);
    hb_machine_reset(&m);
    m=(HBGuestMachine){0};
    assert(cell_fs_mount(&m.files,"/app_home/cell-valley.mesh",bytes,n));
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_OK && result==1 && first.has_scene);
    HBGuestEffects right={0}, held={0};
    assert(hb_machine_frame(&m,10000,hb_guest_input(1,0,true),&result,&right)==PPU_OK && result==2);
    assert(hb_machine_frame(&m,10000,hb_guest_input(1,0,true),&result,&held)==PPU_OK && result==3);
    assert(right.has_scene && held.has_scene && first.scene.count==right.scene.count && right.scene.count==held.scene.count);
    for(unsigned i=0;i<first.scene.count;i++){
        assert(right.scene.v[i].x==first.scene.v[i].x+15);
        assert(held.scene.v[i].x==right.scene.v[i].x);
    }
    uint64_t put=0,get=0;
    assert(m.queue.bound && m.queue.drains==3 && m.queue.wraps==1);
    assert(ppu_read(&m.guest.cpu,m.queue.ctrl,4,&put)==PPU_OK);
    assert(ppu_read(&m.guest.cpu,m.queue.ctrl+4,4,&get)==PPU_OK && get==put && get==m.queue.get);
    assert(get>m.queue.io && get<m.queue.io+m.queue.size && first.has_clear && first.argb==0xff1c3352);
    unsigned first_index=0;
#ifdef EXPECT_ARRAYS
    /* Array submission is compact and independent of vertex count; observed
     * GET points past a 12-byte clear and 18 words, not an immediate stream. */
    assert(m.queue.array_frames==3 && m.queue.vertices_fetched==3*first.scene.count);
#ifdef EXPECT_INDEXED
    unsigned unique=(unsigned)bytes[4]*256+bytes[5],indices=(unsigned)bytes[6]*256+bytes[7];
    assert(unique==137 && indices==207 && m.queue.get-m.queue.io==96);
    assert(m.queue.indexed_frames==3 && m.queue.indices_fetched==3*indices);
#ifdef EXPECT_GCM
    assert(m.queue.gcm && m.queue.io==4096 && m.queue.mem_io==0 && m.queue.mem_size==1048576);
    assert(m.queue.base==m.queue.mem_base+4096);
#endif
    unsigned offset=8+12*unique;
    first_index=(unsigned)bytes[offset]*256+bytes[offset+1];assert(first_index!=0);
#else
    assert(m.queue.get-m.queue.io==84 && !m.queue.indices_fetched);
#endif
    for(unsigned i=0;i<first.scene.count;i++){
        uint32_t words[3]={0,0,0};unsigned v=i;
#ifdef EXPECT_INDEXED
        v=(unsigned)bytes[offset+2*i]*256+bytes[offset+2*i+1];assert(v<unique);
#endif
        for(unsigned j=0;j<3;j++)for(unsigned k=0;k<4;k++)words[j]=(words[j]<<8)|bytes[8+12*v+4*j+k];
        assert(first.scene.v[i].x==(float)words[0] && first.scene.v[i].y==(float)words[1] && first.scene.v[i].argb==words[2]);
    }
    uint64_t color=0;assert(ppu_read(&m.guest.cpu,m.queue.base+0x1008+12*first_index,4,&color)==PPU_OK && color==0xf9cd83ff);
#endif
#ifdef EXPECT_GCM
    /* #29: a live, centered controller shadows the scripted camera when
     * input ownership is not explicit. Reproduce it through this same ELF. */
    HbPadSample idle=hb_guest_gamepad(0,0,0,0,0,0);
    uint32_t live=hb_guest_input(.05f,.5f,false);
    HBSceneInputPhase phases[]={HB_SCENE_LIVE,HB_SCENE_SCRIPT_LEFT,HB_SCENE_SCRIPT_LEFT,
                                HB_SCENE_SCRIPT_RIGHT,HB_SCENE_SCRIPT_RIGHT,HB_SCENE_LIVE};
    const int shifts[]={8,0,0,15,15,8};
    const int axes[]={128,13,13,242,242,128};
    for (unsigned k=0;k<sizeof phases/sizeof phases[0];k++) {
        /* A noisy live pointer/activation and centered physical pad must not
         * displace either scripted phase, including subsequent draw ticks. */
        HBSceneInputRoute route=hb_scene_input_route(phases[k],k%2 ? hb_guest_input(.7,.1,true) : live,true);
        HBGuestEffects out={0};
        int rc=route.physical ? hb_machine_frame_with_pad(&m,10000,route.input,&idle,&result,&out)
                              : hb_machine_frame(&m,10000,route.input,&result,&out);
        assert(rc==PPU_OK && out.has_scene && out.scene.count==first.scene.count);
        assert(m.pad.port0.last.left_x==axes[k]);
        for(unsigned j=0;j<out.scene.count;j++)
            assert(out.scene.v[j].x==first.scene.v[j].x+shifts[k] &&
                   out.scene.v[j].y==first.scene.v[j].y && out.scene.v[j].argb==first.scene.v[j].argb);
    }
    HBSceneInputRoute touch=hb_scene_input_route(HB_SCENE_LIVE,live,false);
    assert(!touch.physical && touch.input==live);
#endif
    uint32_t original=first.scene.v[0].argb;
    assert(original==0xfff9cd83);
    hb_machine_reset(&m); m=(HBGuestMachine){0};
    /* Change the first asset vertex color (not guest code). New scene must track it. */
    unsigned component=16+12*first_index;
    bytes[component]=0xff; bytes[component+1]=0x01; bytes[component+2]=0x02; bytes[component+3]=0x03;
    assert(cell_fs_mount(&m.files,"/app_home/cell-valley.mesh",bytes,n));
    assert(hb_machine_frame(&m,10000,0,&result,&first)==PPU_OK && first.has_scene);
    assert(first.scene.v[0].argb==0xff010203 && result==1);
    hb_machine_reset(&m);
#elif defined(EXPECT_STREAM)
    HBGuestMachine a={0}, b={0}; HBGuestEffects right={0}, other={0};
    assert(hb_machine_frame(&a,10000,hb_guest_input(0,0,false),&result,&first)==PPU_OK);
    assert(result==1 && a.guest.opened && first.has_scene && first.has_clear);
    assert(hb_machine_frame(&a,10000,hb_guest_input(1,0,false),&result,&right)==PPU_OK);
    assert(result==2 && right.has_scene && first.scene.count==right.scene.count);
    for(unsigned i=0;i<right.scene.count;i++)
        assert(first.scene.v[i].x+15==right.scene.v[i].x);
    assert(hb_machine_frame(&b,10000,0,&result,&other)==PPU_OK && result==1);
    assert(hb_machine_frame(&a,10000,0,&result,&other)==PPU_OK && result==3);
    assert(other.scene.v[0].x==first.scene.v[0].x); /* pan back without drift */
    assert(hb_machine_frame(&a,1,0,&result,&other)==PPU_BUDGET && result==3);
    assert(hb_machine_frame(&a,10000,0,&result,&other)==PPU_BUDGET && result==3);
    assert(hb_machine_frame(&b,10000,0,&result,&other)==PPU_OK && result==2);
    hb_machine_reset(&a);
    assert(hb_machine_frame(&a,10000,0,&result,&other)==PPU_OK && result==1);
    hb_machine_reset(&a); hb_machine_reset(&b);
#else
    HBGuestEffects right={0};
    assert(hb_guest_tick(10000,hb_guest_input(0,0,false),&result,&first)==PPU_OK);
    assert(first.has_clear&&first.argb==0xff1c3352&&first.has_scene&&!first.has_menu);
    assert(first.scene.count>90 && result==first.scene.count/3);
    assert(hb_guest_tick(10000,hb_guest_input(1,0,false),&result,&right)==PPU_OK);
    assert(right.has_scene && right.scene.count==first.scene.count);
    for(unsigned i=0;i<first.scene.count;i++){
        assert(right.scene.v[i].x==first.scene.v[i].x+15);
        assert(right.scene.v[i].y==first.scene.v[i].y && right.scene.v[i].argb==first.scene.v[i].argb);
    }
    HBMetalVertex vertices[HB_SCENE_MAX_VERTICES];
    assert(!hb_scene_metal_vertices(&first.scene,vertices,first.scene.count-1));
    assert(hb_scene_metal_vertices(&first.scene,vertices,HB_SCENE_MAX_VERTICES));
    assert(vertices[0].x>-1 && vertices[0].x<1 && vertices[0].y>-1 && vertices[0].y<1);
#endif
    return 0;
}
