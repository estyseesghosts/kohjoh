SoundplateStruct *FieldSystem_GetSoundplateAt(FieldSystem *fieldSystem, int x, int z) {
    MapLoadManager *mapLoadManager = fieldSystem->mapLoadManager;
    u8 idx;
    if (MapLoadManager_GetMapSlotAt(mapLoadManager, x, z, &idx) == FALSE) {
        return NULL;
    }
    return MapLoadManager_GetSoundplates(mapLoadManager, idx);
}
