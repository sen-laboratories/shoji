/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <PopUpMenu.h>
#include <SupportDefs.h>

namespace shoji {

/**
 * The context menu of a view (a right click), opened without waiting for it (Go() asynchronous, as Tracker does): one at a time. Every press of the button that arrives while
 * the menu is coming up would otherwise open a menu of its own, and they close one another (the menu flickers). The menu deletes itself when it
 * is closed.
 *
 *     if (shoji::ContextMenu::IsOpen()) return;
 *     shoji::ContextMenu* menu = new shoji::ContextMenu("values");
 *     ...
 *     menu->Open(ConvertToScreen(where));
 */
class ContextMenu : public BPopUpMenu {
public:
    explicit ContextMenu(const char* name)
        :
        BPopUpMenu(name, false, false)
    {
        SetAsyncAutoDestruct(true);
    }

    virtual ~ContextMenu()
    {
        if (fShown)
            atomic_set(&_OpenCount(), 0);
    }

    /** whether a context menu is open (then a right click opens no other) */
    static bool IsOpen() { return atomic_get(&_OpenCount()) != 0; }

    /** opens the menu at @p screenWhere; if one is open already, this one is deleted */
    void Open(BPoint screenWhere)
    {
        if (atomic_test_and_set(&_OpenCount(), 1, 0) != 0) {
            delete this;
            return;
        }
        fShown = true;
        // (one pixel away from the pointer, so that no item is under it when the menu appears: the first item, New, would open its submenu at once; and the button that
        // is let go near where it was pressed keeps the menu open (the click-to-open rectangle): without it BPopUpMenu ends its first tracking at the release and starts a
        // second one for a click, which closes and opens the submenu under the pointer again, the submenu flickers)
        const BRect clickToOpen(screenWhere.x - 4, screenWhere.y - 4, screenWhere.x + 4, screenWhere.y + 4);
        Go(screenWhere + BPoint(1, 1), true, true, clickToOpen, true);
    }

private:
    // (one for the application: an inline function has one static for all the files that include it)
    static int32& _OpenCount()
    {
        static int32 sOpen = 0;
        return sOpen;
    }

    bool fShown = false;
};

}   // namespace shoji
