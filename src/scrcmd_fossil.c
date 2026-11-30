#include "scrcmd_fossil.h"

#include <nitro.h>
#include <string.h>

#include "constants/items.h"

#include "field/field_system.h"

#include "bag.h"
#include "field_script_context.h"
#include "inlines.h"

#ifdef SDK_PORT
#include <stdio.h>

#include "constants/charcode.h"
#include "constants/field_base_tiles.h"
#include "constants/menu.h"

#include "bg_window.h"
#include "field_message.h"
#include "font.h"
#include "game_options.h"
#include "heap.h"
#include "item.h"
#include "menu.h"
#include "render_window.h"
#include "save_player.h"
#include "script_manager.h"
#include "sound_playback.h"
#include "string_gf.h"
#include "string_list.h"
#include "system.h"
#include "text.h"

#include "port/charcode_convert.h"
#include "port/sim_config_prj.h"
#endif

static const struct {
    u16 item;
    u16 species;
} sFossilItemToSpeciesMapping[] = {
    { .item = ITEM_OLD_AMBER, .species = SPECIES_AERODACTYL },
    { .item = ITEM_HELIX_FOSSIL, .species = SPECIES_OMANYTE },
    { .item = ITEM_DOME_FOSSIL, .species = SPECIES_KABUTO },
    { .item = ITEM_ROOT_FOSSIL, .species = SPECIES_LILEEP },
    { .item = ITEM_CLAW_FOSSIL, .species = SPECIES_ANORITH },
    { .item = ITEM_ARMOR_FOSSIL, .species = SPECIES_SHIELDON },
    { .item = ITEM_SKULL_FOSSIL, .species = SPECIES_CRANIDOS },
};

static u16 CountAllFossils(Bag *bag)
{
    u16 totalCount = 0;

    for (u8 i = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
        totalCount += Bag_GetItemQuantity(bag, sFossilItemToSpeciesMapping[i].item, HEAP_ID_FIELD1);
    }

    return totalCount;
}

#ifdef SDK_PORT
enum {
    FOSSIL_TRADE_WAIT_ASK = 0,
    FOSSIL_TRADE_YES_NO,
    FOSSIL_TRADE_WAIT_CHOOSE_GIVE,
    FOSSIL_TRADE_CHOOSE_GIVE,
    FOSSIL_TRADE_WAIT_CHOOSE_RECEIVE,
    FOSSIL_TRADE_CHOOSE_RECEIVE,
    FOSSIL_TRADE_WAIT_RESULT_PRINT,
    FOSSIL_TRADE_WAIT_RESULT_BUTTON,
};

typedef struct FossilTradeState {
    u16 *destVar;
    int state;
    u16 giveItem;
    u16 wantItem;
    Menu *yesNoMenu;
    Menu *listMenu;
    StringList *choices;
    Window menuWindow;
    BOOL menuOpen;
} FossilTradeState;

static const WindowTemplate sFossilYesNoTemplate = {
    .bgLayer = BG_LAYER_MAIN_3,
    .tilemapLeft = 25,
    .tilemapTop = 13,
    .width = YES_NO_MENU_TILE_W,
    .height = YES_NO_MENU_TILE_H,
    .palette = 13,
    .baseTile = BASE_TILE_YES_NO_MENU,
};

static FossilTradeState *sFossilTrade = NULL;

static void FossilTrade_AppendAscii(String *dst, const char *text)
{
    charcode_t chars[128];
    int len = CharCode_FromAscii(text, chars, NELEMS(chars));

    for (int i = 0; i < len; i++) {
        String_AppendChar(dst, chars[i]);
    }
}

static void FossilTrade_AppendItemName(String *dst, u16 item)
{
    String *name = String_Init(32, HEAP_ID_FIELD1);
    Item_LoadName(name, item, HEAP_ID_FIELD1);
    String_Concat(dst, name);
    String_Free(name);
}

static void FossilTrade_StartPrint(FieldSystem *fieldSystem)
{
    Window *msgWindow = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_WINDOW);
    u8 *isOpen = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_IS_MSG_BOX_OPEN);
    u8 *messageID = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_ID);
    String **msgBuf = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_BUF);

    if (*isOpen == FALSE) {
        FieldMessage_AddWindow(fieldSystem->bgConfig, msgWindow, BG_LAYER_MAIN_3);
        FieldMessage_DrawWindow(msgWindow, SaveData_GetOptions(fieldSystem->saveData));
        *isOpen = TRUE;
    }

    Window_FillTilemap(msgWindow, 15);
    *messageID = FieldMessage_Print(msgWindow, *msgBuf, SaveData_GetOptions(fieldSystem->saveData), TRUE);
}

static void FossilTrade_PrintSimple(FieldSystem *fieldSystem, const char *text)
{
    String **msgBuf = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_BUF);
    String_Clear(*msgBuf);
    FossilTrade_AppendAscii(*msgBuf, text);
    FossilTrade_StartPrint(fieldSystem);
}

static void FossilTrade_PrintChooseReceive(FieldSystem *fieldSystem, u16 giveItem)
{
    String **msgBuf = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_BUF);
    String_Clear(*msgBuf);
    FossilTrade_AppendAscii(*msgBuf, "Trade your ");
    FossilTrade_AppendItemName(*msgBuf, giveItem);
    FossilTrade_AppendAscii(*msgBuf, " for\nwhich Fossil?");
    FossilTrade_StartPrint(fieldSystem);
}

static void FossilTrade_PrintResult(FieldSystem *fieldSystem, u16 giveItem, u16 wantItem)
{
    String **msgBuf = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_BUF);
    const char *article = (wantItem == ITEM_OLD_AMBER) ? "" : (wantItem == ITEM_ARMOR_FOSSIL) ? "an " : "a ";

    String_Clear(*msgBuf);
    FossilTrade_AppendAscii(*msgBuf, "Done! Traded your ");
    FossilTrade_AppendItemName(*msgBuf, giveItem);
    FossilTrade_AppendAscii(*msgBuf, "\nfor ");
    FossilTrade_AppendAscii(*msgBuf, article);
    FossilTrade_AppendItemName(*msgBuf, wantItem);
    FossilTrade_AppendAscii(*msgBuf, "!");
    FossilTrade_StartPrint(fieldSystem);
}

static void FossilTrade_AddCancelChoice(StringList *choices)
{
    String *cancelStr = String_Init(16, HEAP_ID_FIELD1);
    FossilTrade_AppendAscii(cancelStr, "Cancel");
    StringList_AddFromString(choices, cancelStr, MENU_CANCEL);
    String_Free(cancelStr);
}

static void FossilTrade_OpenListMenu(FieldSystem *fieldSystem, FossilTradeState *s, int count)
{
    u32 maxWidth = 0;

    for (int i = 0; i < count; i++) {
        u32 width = Font_CalcStringWidthWithCursorControl(FONT_SYSTEM, (String *)s->choices[i].entry);
        if (maxWidth < width) {
            maxWidth = width;
        }
    }

    u32 tileWidth = (maxWidth + 12 + 7) / 8;
    if (tileWidth < 8) {
        tileWidth = 8;
    } else if (tileWidth > 18) {
        tileWidth = 18;
    }

    Window_Add(fieldSystem->bgConfig, &s->menuWindow, BG_LAYER_MAIN_3, 1, 1, (u8)tileWidth, (u8)(count * 2), 13, (1 + (10 * 4)) + (10 * 2));
    LoadStandardWindowGraphics(fieldSystem->bgConfig, BG_LAYER_MAIN_3, BASE_TILE_STANDARD_WINDOW_FRAME, 11, STANDARD_WINDOW_SYSTEM, HEAP_ID_FIELD1);
    Window_DrawStandardFrame(&s->menuWindow, TRUE, BASE_TILE_STANDARD_WINDOW_FRAME, 11);

    MenuTemplate tmpl;
    tmpl.choices = s->choices;
    tmpl.window = &s->menuWindow;
    tmpl.fontID = FONT_SYSTEM;
    tmpl.xSize = 1;
    tmpl.ySize = (u8)count;
    tmpl.lineSpacing = 0;
    tmpl.suppressCursor = FALSE;
    tmpl.loopAround = (count >= 4) ? TRUE : FALSE;

    s->listMenu = Menu_NewSimple(&tmpl, 0, HEAP_ID_FIELD1);
    s->menuOpen = TRUE;
}

static void FossilTrade_CloseListMenu(FossilTradeState *s)
{
    if (s->listMenu != NULL) {
        Menu_Free(s->listMenu, NULL);
        s->listMenu = NULL;
    }

    if (s->menuOpen) {
        Window_EraseStandardFrame(&s->menuWindow, FALSE);
        Window_Remove(&s->menuWindow);
        s->menuOpen = FALSE;
    }

    if (s->choices != NULL) {
        StringList_Free(s->choices);
        s->choices = NULL;
    }
}

static void FossilTrade_OpenGiveMenu(FieldSystem *fieldSystem, FossilTradeState *s)
{
    Bag *bag = SaveData_GetBag(fieldSystem->saveData);
    s->choices = StringList_New(NELEMS(sFossilItemToSpeciesMapping) + 1, HEAP_ID_FIELD1);
    int count = 0;

    for (u8 i = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
        u16 item = sFossilItemToSpeciesMapping[i].item;
        u16 qty = Bag_GetItemQuantity(bag, item, HEAP_ID_FIELD1);
        if (qty == 0) {
            continue;
        }

        String *entry = String_Init(40, HEAP_ID_FIELD1);
        FossilTrade_AppendItemName(entry, item);
        if (qty > 1) {
            char suffix[16];
            snprintf(suffix, sizeof(suffix), " x%u", (unsigned)qty);
            FossilTrade_AppendAscii(entry, suffix);
        }
        StringList_AddFromString(s->choices, entry, item);
        String_Free(entry);
        count++;
    }

    FossilTrade_AddCancelChoice(s->choices);
    count++;

    FossilTrade_OpenListMenu(fieldSystem, s, count);
}

static void FossilTrade_OpenReceiveMenu(FieldSystem *fieldSystem, FossilTradeState *s)
{
    s->choices = StringList_New(NELEMS(sFossilItemToSpeciesMapping), HEAP_ID_FIELD1);
    int count = 0;

    for (u8 i = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
        u16 item = sFossilItemToSpeciesMapping[i].item;
        if (item == s->giveItem) {
            continue;
        }

        String *entry = String_Init(32, HEAP_ID_FIELD1);
        FossilTrade_AppendItemName(entry, item);
        StringList_AddFromString(s->choices, entry, item);
        String_Free(entry);
        count++;
    }

    FossilTrade_AddCancelChoice(s->choices);
    count++;

    FossilTrade_OpenListMenu(fieldSystem, s, count);
}

static BOOL FossilTrade_Finish(FieldSystem *fieldSystem, FossilTradeState *s)
{
    Bag *bag = SaveData_GetBag(fieldSystem->saveData);
    if (s->destVar != NULL) {
        *s->destVar = CountAllFossils(bag);
    }

    if (s->yesNoMenu != NULL) {
        Menu_DestroyForExit(s->yesNoMenu, HEAP_ID_FIELD1);
        s->yesNoMenu = NULL;
    }

    FossilTrade_CloseListMenu(s);
    Heap_Free(s);
    if (sFossilTrade == s) {
        sFossilTrade = NULL;
    }

    return TRUE;
}

static BOOL FossilTrade_Resume(ScriptContext *ctx)
{
    FieldSystem *fieldSystem = ctx->fieldSystem;
    FossilTradeState *s = sFossilTrade;

    if (s == NULL) {
        return TRUE;
    }

    u8 *messageID = FieldSystem_GetScriptMemberPtr(fieldSystem, SCRIPT_MANAGER_MESSAGE_ID);
    Bag *bag = SaveData_GetBag(fieldSystem->saveData);

    switch (s->state) {
    case FOSSIL_TRADE_WAIT_ASK:
        if (!FieldMessage_FinishedPrinting(*messageID)) {
            return FALSE;
        }
        LoadStandardWindowGraphics(fieldSystem->bgConfig, BG_LAYER_MAIN_3, BASE_TILE_STANDARD_WINDOW_FRAME, 11, STANDARD_WINDOW_SYSTEM, HEAP_ID_FIELD1);
        s->yesNoMenu = Menu_MakeYesNoChoice(fieldSystem->bgConfig, &sFossilYesNoTemplate, BASE_TILE_STANDARD_WINDOW_FRAME, 11, HEAP_ID_FIELD1);
        s->state = FOSSIL_TRADE_YES_NO;
        return FALSE;

    case FOSSIL_TRADE_YES_NO: {
        menu_selection_t choice = Menu_ProcessInputAndHandleExit(s->yesNoMenu, HEAP_ID_FIELD1);
        if (choice == MENU_NOTHING_CHOSEN) {
            return FALSE;
        }
        s->yesNoMenu = NULL;

        if (choice != MENU_YES) {
            return FossilTrade_Finish(fieldSystem, s);
        }

        int distinctCount = 0;
        u16 onlyFossil = ITEM_NONE;
        for (u8 i = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
            u16 item = sFossilItemToSpeciesMapping[i].item;
            if (Bag_GetItemQuantity(bag, item, HEAP_ID_FIELD1) > 0) {
                onlyFossil = item;
                distinctCount++;
            }
        }

        if (distinctCount == 0) {
            return FossilTrade_Finish(fieldSystem, s);
        }

        if (distinctCount == 1) {
            s->giveItem = onlyFossil;
            FossilTrade_PrintChooseReceive(fieldSystem, s->giveItem);
            s->state = FOSSIL_TRADE_WAIT_CHOOSE_RECEIVE;
        } else {
            FossilTrade_PrintSimple(fieldSystem, "Which Fossil would you like to\ntrade away?");
            s->state = FOSSIL_TRADE_WAIT_CHOOSE_GIVE;
        }
        return FALSE;
    }

    case FOSSIL_TRADE_WAIT_CHOOSE_GIVE:
        if (!FieldMessage_FinishedPrinting(*messageID)) {
            return FALSE;
        }
        FossilTrade_OpenGiveMenu(fieldSystem, s);
        s->state = FOSSIL_TRADE_CHOOSE_GIVE;
        return FALSE;

    case FOSSIL_TRADE_CHOOSE_GIVE: {
        menu_selection_t choice = Menu_ProcessInput(s->listMenu);
        if (choice == MENU_NOTHING_CHOSEN) {
            return FALSE;
        }
        FossilTrade_CloseListMenu(s);

        if (choice == MENU_CANCEL) {
            return FossilTrade_Finish(fieldSystem, s);
        }

        s->giveItem = (u16)choice;
        FossilTrade_PrintChooseReceive(fieldSystem, s->giveItem);
        s->state = FOSSIL_TRADE_WAIT_CHOOSE_RECEIVE;
        return FALSE;
    }

    case FOSSIL_TRADE_WAIT_CHOOSE_RECEIVE:
        if (!FieldMessage_FinishedPrinting(*messageID)) {
            return FALSE;
        }
        FossilTrade_OpenReceiveMenu(fieldSystem, s);
        s->state = FOSSIL_TRADE_CHOOSE_RECEIVE;
        return FALSE;

    case FOSSIL_TRADE_CHOOSE_RECEIVE: {
        menu_selection_t choice = Menu_ProcessInput(s->listMenu);
        if (choice == MENU_NOTHING_CHOSEN) {
            return FALSE;
        }
        FossilTrade_CloseListMenu(s);

        if (choice == MENU_CANCEL) {
            return FossilTrade_Finish(fieldSystem, s);
        }

        s->wantItem = (u16)choice;
        if (!Bag_TryRemoveItem(bag, s->giveItem, 1, HEAP_ID_FIELD1)) {
            return FossilTrade_Finish(fieldSystem, s);
        }

        if (!Bag_TryAddItem(bag, s->wantItem, 1, HEAP_ID_FIELD1)) {
            Bag_TryAddItem(bag, s->giveItem, 1, HEAP_ID_FIELD1);
            FossilTrade_PrintSimple(fieldSystem, "Your Bag has no room for that\nFossil!");
        } else {
            Sound_PlayEffect(SEQ_SE_DP_CARD2_sseq);
            FossilTrade_PrintResult(fieldSystem, s->giveItem, s->wantItem);
        }

        s->state = FOSSIL_TRADE_WAIT_RESULT_PRINT;
        return FALSE;
    }

    case FOSSIL_TRADE_WAIT_RESULT_PRINT:
        if (!FieldMessage_FinishedPrinting(*messageID)) {
            return FALSE;
        }
        s->state = FOSSIL_TRADE_WAIT_RESULT_BUTTON;
        return FALSE;

    case FOSSIL_TRADE_WAIT_RESULT_BUTTON:
        if (JOY_NEW(PAD_BUTTON_A | PAD_BUTTON_B) || gSystem.touchPressed) {
            Sound_PlayEffect(SE_CONFIRM_sseq_3);
            FossilTrade_PrintSimple(fieldSystem, "Would you like to trade another\nFossil?");
            s->state = FOSSIL_TRADE_WAIT_ASK;
        }
        return FALSE;
    }

    return FossilTrade_Finish(fieldSystem, s);
}

static BOOL FossilTrade_Begin(ScriptContext *ctx, u16 *destVar)
{
    if (sFossilTrade != NULL) {
        FossilTrade_Finish(ctx->fieldSystem, sFossilTrade);
    }

    FossilTradeState *s = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof(FossilTradeState));
    memset(s, 0, sizeof(*s));
    s->destVar = destVar;
    s->state = FOSSIL_TRADE_WAIT_ASK;
    sFossilTrade = s;

    FossilTrade_PrintSimple(ctx->fieldSystem, "Would you like to trade one of your\nFossils for a different one?");
    ScriptContext_Pause(ctx, FossilTrade_Resume);
    return TRUE;
}
#endif

BOOL ScrCmd_GetFossilCount(ScriptContext *ctx)
{
    FieldSystem *fieldSystem = ctx->fieldSystem;
    u16 *destVar = ScriptContext_GetVarPointer(ctx);
    u16 totalCount = CountAllFossils(SaveData_GetBag(fieldSystem->saveData));

    *destVar = totalCount;

#ifdef SDK_PORT
    if (totalCount > 0 && SIM_Config_prj_GetConfig()->tradeFossils) {
        return FossilTrade_Begin(ctx, destVar);
    }
#endif

    return FALSE;
}

BOOL ScrCmd_GetSpeciesFromFossil(ScriptContext *ctx)
{
    u16 i;
    u16 *destVar = ScriptContext_GetVarPointer(ctx);
    u16 inputItemID = ScriptContext_GetVar(ctx);

    *destVar = 0;

    for (i = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
        if (sFossilItemToSpeciesMapping[i].item == inputItemID) {
            *destVar = sFossilItemToSpeciesMapping[i].species;
            break;
        }
    }

    return FALSE;
}

BOOL ScrCmd_FindFossilAtThreshold(ScriptContext *ctx)
{
    FieldSystem *fieldSystem = ctx->fieldSystem;
    u8 i;
    u16 currentCount;
    u16 *outItemID = ScriptContext_GetVarPointer(ctx);
    u16 *outIndex = ScriptContext_GetVarPointer(ctx);
    u16 threshold = ScriptContext_GetVar(ctx);

    *outItemID = 0;
    *outIndex = 0;

    for (i = 0, currentCount = 0; i < NELEMS(sFossilItemToSpeciesMapping); i++) {
        currentCount += Bag_GetItemQuantity(SaveData_GetBag(fieldSystem->saveData), sFossilItemToSpeciesMapping[i].item, HEAP_ID_FIELD1);

        if (currentCount >= threshold) {
            *outItemID = sFossilItemToSpeciesMapping[i].item;
            *outIndex = i;
            break;
        }
    }

    return FALSE;
}

BOOL ScrCmd_Dummy_1F2(ScriptContext *ctx)
{
    return FALSE;
}

BOOL ScrCmd_Dummy_1F3(ScriptContext *ctx)
{
    return FALSE;
}
