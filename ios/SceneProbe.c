#include "GuestBridge.h"
#include "RSXScene.h"
#include <assert.h>
int main(void) {
    HBGuestEffects first={0};
    uint64_t result=1234;
#ifdef EXPECT_SCENE_FAULT
    assert(hb_guest_tick(10000,0,&result,&first)==PPU_SYSCALL);
    assert(result==1234 && !first.has_clear && !first.has_scene);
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
