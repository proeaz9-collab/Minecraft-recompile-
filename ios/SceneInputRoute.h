#ifndef HB_SCENE_INPUT_ROUTE_H
#define HB_SCENE_INPUT_ROUTE_H
#include "GuestBridge.h"

/* A screenshot fixture owns its input for both ABIs until the process exits.
 * Rendering and the guest's public pad import remain the production paths. */
typedef enum { HB_SCENE_LIVE, HB_SCENE_SCRIPT_LEFT, HB_SCENE_SCRIPT_RIGHT } HBSceneInputPhase;
typedef struct { uint32_t input; bool physical; } HBSceneInputRoute;
static inline HBSceneInputRoute hb_scene_input_route(HBSceneInputPhase phase,
                                                     uint32_t live, bool physical) {
    if (phase == HB_SCENE_LIVE) return (HBSceneInputRoute){live,physical};
    return (HBSceneInputRoute){hb_guest_input(phase == HB_SCENE_SCRIPT_LEFT ? .05f : .95f,
                                              .5f,false),false};
}
#endif
