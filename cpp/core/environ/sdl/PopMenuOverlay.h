/**
 * @file PopMenuOverlay.h
 * @brief SDL/GLES in-game popup menu (MenuItem.TrackPopup / TVPShowPopMenu).
 */
#pragma once

class tTJSNI_MenuItem;

/** Modal GLES overlay list UI; blocks until dismissed. */
void TVPShowPopMenuOverlay(tTJSNI_MenuItem *menu);

/** True while the overlay nested loop is running (block game input). */
bool TVPIsPopMenuActive();
