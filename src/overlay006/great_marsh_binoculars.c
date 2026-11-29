#include "overlay006/great_marsh_binoculars.h"

#include <nitro.h>
#include <string.h>
#ifdef SDK_PORT
#include <stdlib.h>
#endif

#include "constants/species.h"
#include "generated/map_headers.h"

#include "field/field_system.h"
#include "overlay006/dual_slot_encounters.h"
#include "overlay006/great_marsh_daily_encounters.h"
#include "overlay006/wild_encounters.h"

#include "field_system.h"
#include "great_marsh_lookout.h"
#include "heap.h"
#include "inlines.h"
#include "location.h"
#include "map_header_data.h"
#include "map_matrix.h"
#include "narc.h"
#include "player_avatar.h"
#include "pokedex.h"
#include "special_encounter.h"

int GreatMarshBinoculars_GetMonSpecies(FieldSystem *fieldSystem)
{
    int encounterTable[MAX_GRASS_ENCOUNTERS];

    WildEncounters *encounterData = MapHeaderData_GetWildEncounters(fieldSystem);
    if (encounterData == NULL) {
        return SPECIES_WOOPER;
    }

    for (u8 i = 0; i < MAX_GRASS_ENCOUNTERS; i++) {
        encounterTable[i] = encounterData->grassEncounters.encounters[i].species;
    }

    BOOL natDexObtained = Pokedex_IsNationalDexObtained(SaveData_GetPokedex(FieldSystem_GetSaveData(fieldSystem)));

    ReplaceGreatMarshDailyEncounters(SpecialEncounter_GetDailyMon(SaveData_GetSpecialEncounters(fieldSystem->saveData), DAILY_MARSH), natDexObtained, fieldSystem->location->mapHeaderID, &encounterTable[6], &encounterTable[7]);
    WildEncounters_ReplaceTimedEncounters(encounterData, &encounterTable[2], &encounterTable[3]);
    WildEncounters_ReplaceDualSlotEncounters(encounterData, natDexObtained, &encounterTable[8], &encounterTable[9]);

    return encounterTable[LCRNG_RandMod(MAX_GRASS_ENCOUNTERS)];
}

GreatMarshBinoculars *GreatMarshBinoculars_InitData(const enum HeapID heapID, FieldSystem *fieldSystem)
{
    u8 i;
    GreatMarshBinoculars *binocularsData = Heap_AllocAtEnd(heapID, sizeof(GreatMarshBinoculars));
    binocularsData->fieldSystem = fieldSystem;

    u8 randIndex;
#ifdef SDK_PORT
    u32 size = 0;
    BinocularCoords *coordData = NARC_PortReadMember(NARC_INDEX_ARC__ENCDATA_EX, 11, &size);
    u32 coordCount = (coordData != NULL) ? (size / sizeof(BinocularCoords)) : 0;

    for (i = 0; i < BINOCULARS_CYCLE_COUNT; i++) {
        if (coordCount > 0) {
            u32 mod = coordCount < 36 ? coordCount : 36;
            randIndex = (u8)LCRNG_RandMod(mod);
            binocularsData->coordsList[i].x = coordData[randIndex].x;
            binocularsData->coordsList[i].z = coordData[randIndex].z;
        } else {
            binocularsData->coordsList[i].x = PlayerAvatar_GetXPos(fieldSystem->playerAvatar);
            binocularsData->coordsList[i].z = PlayerAvatar_GetZPos(fieldSystem->playerAvatar);
        }
    }

    binocularsData->coordsList[BINOCULARS_CYCLE_COUNT].x = PlayerAvatar_GetXPos(fieldSystem->playerAvatar);
    binocularsData->coordsList[BINOCULARS_CYCLE_COUNT].z = PlayerAvatar_GetZPos(fieldSystem->playerAvatar);
    binocularsData->lookoutMapHeaderID = fieldSystem->location->mapHeaderID;
    free(coordData);
#else
    BinocularCoords *coordData = NARC_AllocAtEndAndReadWholeMemberByIndexPair(NARC_INDEX_ARC__ENCDATA_EX, 11, HEAP_ID_FIELD1);

    for (i = 0; i < BINOCULARS_CYCLE_COUNT; i++) {
        randIndex = LCRNG_RandMod(36);
        binocularsData->coordsList[i].x = coordData[randIndex].x;
        binocularsData->coordsList[i].z = coordData[randIndex].z;
    }

    binocularsData->coordsList[BINOCULARS_CYCLE_COUNT].x = PlayerAvatar_GetXPos(fieldSystem->playerAvatar);
    binocularsData->coordsList[BINOCULARS_CYCLE_COUNT].z = PlayerAvatar_GetZPos(fieldSystem->playerAvatar);
    binocularsData->lookoutMapHeaderID = fieldSystem->location->mapHeaderID;
    Heap_Free(coordData);
#endif

    return binocularsData;
}

void GreatMarshBinoculars_FreeData(GreatMarshBinoculars *data)
{
    Heap_Free(data);
}

void GreatMarshBinoculars_SetNextLocationWithCoords(const u8 cycleNum, GreatMarshBinoculars *binocularsData)
{
    enum MapHeaderID nextMapHeaderID;
    int nextX, nextZ;

    if (cycleNum == 0) {
        int v3 = 240; // member number for NARC_INDEX_FIELDDATA__MAPMATRIX__MAP_MATRIX. Not sure what it represents exactly.
        nextX = binocularsData->coordsList[cycleNum].x / 32;
        nextZ = binocularsData->coordsList[cycleNum].z / 32;
        nextMapHeaderID = MapMatrixData_GetMapHeaderIDAtCoords(v3, nextX, nextZ);
    } else if (cycleNum == BINOCULARS_CYCLE_COUNT) {
        nextMapHeaderID = binocularsData->lookoutMapHeaderID;
    } else {
        nextX = binocularsData->coordsList[cycleNum].x / 32;
        nextZ = binocularsData->coordsList[cycleNum].z / 32;
        nextMapHeaderID = MapMatrix_GetMapHeaderIDAtCoords(binocularsData->fieldSystem->mapMatrix, nextX, nextZ);
    }

    Location_Set(&binocularsData->viewLocation, nextMapHeaderID, -1, binocularsData->coordsList[cycleNum].x, binocularsData->coordsList[cycleNum].z, 0);
}

Location *GreatMarshBinoculars_GetLocation(GreatMarshBinoculars *binocData)
{
    return &binocData->viewLocation;
}
