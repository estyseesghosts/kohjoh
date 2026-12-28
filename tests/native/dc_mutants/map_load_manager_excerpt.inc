static BOOL MapMatrixIndex_IsSameRow(int index1, int index2, int width) {
    if (index1 / width == index2 / width) {
        return TRUE;
    }
    return FALSE;
}

// The quarter of its map the tile is in
int TileIndex_GetQuadrant(int tile, int stride) {
    int z = (int)((u32)tile / (u32)stride) % MAP_TILES_COUNT_Z;
    int x = tile & (MAP_TILES_COUNT_X - 1);

    if (x < MAP_TILES_COUNT_X / 2) {
        if (z < MAP_TILES_COUNT_Z / 2) {
            return MAP_QUADRANT_TOP_LEFT;
        }
        return MAP_QUADRANT_BOTTOM_LEFT;
    }
    if (z < MAP_TILES_COUNT_Z / 2) {
        return MAP_QUADRANT_TOP_RIGHT;
    }
    return MAP_QUADRANT_BOTTOM_RIGHT;
}

// The window cell holding the map at matrixIndex, MAP_LOAD_NUM_SLOTS if it is not loaded
u8 MapLoadManager_GetMapSlotOfMatrixIndex(int matrixIndex, int unused, MapLoadManager *mapLoadManager) {
    if (mapLoadManager->currentMatrixIndex == matrixIndex) {
        return mapLoadManager->currentMapSlot;
    }
    GF_ASSERT(matrixIndex != -1);
    switch (mapLoadManager->currentMapSlot) {
    case 0:
        if (mapLoadManager->width == matrixIndex - mapLoadManager->currentMatrixIndex) {
            return mapLoadManager->currentMapSlot + 2;
        }
        if (matrixIndex - mapLoadManager->currentMatrixIndex == 1 && MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot + 1;
        }
        if (mapLoadManager->width + 1 == matrixIndex - mapLoadManager->currentMatrixIndex && !MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot + 3;
        }
        return MAP_LOAD_NUM_SLOTS;
    case 1:
        if (mapLoadManager->width == matrixIndex - mapLoadManager->currentMatrixIndex) {
            return mapLoadManager->currentMapSlot + 2;
        }
        if (mapLoadManager->currentMatrixIndex - matrixIndex == 1 && MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot - 1;
        }
        if (mapLoadManager->width - 1 == matrixIndex - mapLoadManager->currentMatrixIndex && !MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot + 1;
        }
        return MAP_LOAD_NUM_SLOTS;
    case 2:
        if (mapLoadManager->width == mapLoadManager->currentMatrixIndex - matrixIndex) {
            return mapLoadManager->currentMapSlot - 2;
        }
        if (mapLoadManager->width - 1 == mapLoadManager->currentMatrixIndex - matrixIndex && !MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot - 1;
        }
        if (matrixIndex - mapLoadManager->currentMatrixIndex == 1 && MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot + 1;
        }
        return MAP_LOAD_NUM_SLOTS;
    case 3:
        if (mapLoadManager->width == mapLoadManager->currentMatrixIndex - matrixIndex) {
            return mapLoadManager->currentMapSlot - 2;
        }
        if (mapLoadManager->width + 1 == mapLoadManager->currentMatrixIndex - matrixIndex && !MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot - 3;
        }
        if (mapLoadManager->currentMatrixIndex - matrixIndex == 1 && MapMatrixIndex_IsSameRow(mapLoadManager->currentMatrixIndex, matrixIndex, mapLoadManager->width)) {
            return mapLoadManager->currentMapSlot - 1;
        }
        return MAP_LOAD_NUM_SLOTS;
    }
    return MAP_LOAD_NUM_SLOTS;
}

// The window cell holding tile (x, z); FALSE if its map is not loaded
BOOL MapLoadManager_GetMapSlotAt(MapLoadManager *mapLoadManager, int x, int z, u8 *mapSlot) {
    u32 matrixIndex = (z / 32) * mapLoadManager->width + x / 32;
    u32 slot;
    int stride, tileRow;

    if (matrixIndex >= mapLoadManager->width * mapLoadManager->height && CommState_SetError(1)) {
        return FALSE;
    }
    GF_ASSERT(matrixIndex < mapLoadManager->width * mapLoadManager->height);
    stride = mapLoadManager->stride;
    tileRow = z;
    tileRow = tileRow * stride;
    slot = MapLoadManager_GetMapSlotOfMatrixIndex(matrixIndex, TileIndex_GetQuadrant(x + tileRow, stride), mapLoadManager);
    if (mapSlot != NULL) {
        *mapSlot = slot;
    }
    if (slot > 3) {
        return FALSE;
    }
    return TRUE;
}

SoundplateStruct *MapLoadManager_GetSoundplates(MapLoadManager *mapLoadManager, u8 mapSlot) {
    return (SoundplateStruct *)&mapLoadManager->maps[mapSlot]->soundplates;
}
