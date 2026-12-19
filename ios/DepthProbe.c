#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    HBGuestMachine m={0};HBGuestEffects off={0};uint64_t counter=0;
#ifdef EXPECT_DEPTH_FAULT
    off.argb=42;assert(hb_machine_frame(&m,2000,200,&counter,&off)==PPU_SYSCALL);
    assert(off.argb==42 && !off.has_scene && counter==0);
#else
    HBGuestEffects on={0};HBMetalVertex vertices[6];
    assert(hb_machine_frame(&m,2000,0,&counter,&off)==PPU_OK && counter==1);
    assert(hb_machine_frame(&m,2000,255,&counter,&on)==PPU_OK && counter==2);
    assert(off.has_scene && on.has_scene && off.scene.count==6 && on.scene.count==6);
    assert(!off.scene.depth_test && on.scene.depth_test && on.scene.depth_write);
    for(unsigned i=0;i<6;i++){
        HBSceneVertex a=off.scene.v[i],b=on.scene.v[i];
        assert(a.x==b.x && a.y==b.y && a.z==b.z && a.argb==b.argb);
    }
    assert(hb_scene_metal_vertices(&on.scene,vertices,6));
    assert(vertices[0].z==.125f && vertices[1].z==.875f && vertices[2].z==.5f);
    assert(vertices[3].z==.5f && vertices[4].z==.5f && vertices[5].z==.5f);
    assert(vertices[0].argb==0xffe56d46 && vertices[5].argb==0xff43bdde);
#endif
    hb_machine_reset(&m);puts("Translated depth fixture: state, vertex ordering and finite normalized Z verified.");
}
