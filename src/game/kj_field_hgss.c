/*
 * kj_field_hgss.c: what the port's own field tasks share in HeartGold.
 */

#include "global.h"

#include "follow_mon.h"
#include "map_object.h"

#include "kj_field.h"

BOOL NitroPort_PauseField(FieldSystem *field) {
    LocalMapObject *follower = FollowMon_IsActive(field) ? FollowMon_GetMapObject(field) : NULL;
    const BOOL moving = follower != NULL && MapObject_CheckSingleMovement(follower);

    MapObjectManager_PauseAllMovement(field->mapObjectManager);
    if (moving) {
        MapObject_UnpauseMovement(follower);
    }
    return !moving;
}
