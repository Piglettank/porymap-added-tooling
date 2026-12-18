#pragma once
#ifndef ITEMBALL_H
#define ITEMBALL_H

#include <QString>

// Field values for item ball object events, following pokeemerald-expansion's convention:
// the item is stored in 'trainer_sight_or_berry_tree_id', the quantity in 'movement_range_x',
// and every item ball uses the shared script 'Common_EventScript_FindItem'.
namespace ItemBall {
    inline const QString gfx = QStringLiteral("OBJ_EVENT_GFX_ITEM_BALL");
    inline const QString script = QStringLiteral("Common_EventScript_FindItem");
    inline const QString movement = QStringLiteral("MOVEMENT_TYPE_FACE_DOWN");
    inline const QString trainerType = QStringLiteral("TRAINER_TYPE_NONE");
    constexpr int maxQuantity = 999;
}

#endif // ITEMBALL_H
