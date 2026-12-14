/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <string>
#include <vector>

#include <Font.h>
#include <GroupView.h>
#include <Messenger.h>

class BButton;
class BMenuField;
class BPopUpMenu;
class BStringView;

/** the font of @p family and @p style (empty: the regular one) into @p font; false, and nothing changed, if it is not installed */
bool ShojiSetFont(BFont* font, const std::string& family, const std::string& style);

/**
 * A font and its size, with a line of text that shows them (`kind = font` of a settings form): a menu of the families, each in its own font and with its styles in a submenu, the
 * suggested ones first; a menu of sizes; and buttons of the form at the end of that line. The value is `family|style|size`, an empty part stands for that of the program.
 * The message is sent to the target when the person chooses, with the value in the field `value`.
 */
class ShojiFontControl : public BGroupView {
public:
                            ShojiFontControl(const char* name, const std::vector<std::string>& suggested, BMessage* message);
    virtual                ~ShojiFontControl();

    /** shows a value; nothing is sent */
    void                    SetValue(const std::string& value);
    std::string             Value() const;
    void                    SetEnabled(bool enabled);
    /** a button at the end of the line of the menus */
    void                    AddButton(BButton* button);
    /** who gets the message of the control, and those of its buttons */
    void                    SetTarget(BHandler* target);

    virtual void            AttachedToWindow();
    virtual void            MessageReceived(BMessage* message);

private:
    BPopUpMenu*             _FontMenu(const std::vector<std::string>& suggested);
    void                    _Show();

    BMessage*               fMessage;
    BMessenger              fTarget;
    BMenuField*             fFontField;
    BMenuField*             fSizeField;
    BPopUpMenu*             fFonts;
    BPopUpMenu*             fSizes;
    BGroupView*             fLine;
    BStringView*            fSample;
    std::vector<BButton*>   fButtons;
    std::string             fFamily;
    std::string             fStyle;
    int                     fSize;
};
