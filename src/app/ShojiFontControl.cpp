/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiFontControl.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <Button.h>
#include <Catalog.h>
#include <LayoutBuilder.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <StringView.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiFontControl"

static const uint32 kMsgFont = 'SFfn';
static const uint32 kMsgSize = 'SFsz';
static const int kSizes[] = {10, 11, 12, 13, 14, 16, 18, 20, 24};


bool ShojiSetFont(BFont* font, const std::string& family, const std::string& style)
{
    font_family name;
    strlcpy(name, family.c_str(), sizeof(name));
    const int32 count = family.empty() ? 0 : count_font_styles(name);
    if (count <= 0)
        return false;
    // (the style that is asked for, else the regular one, else the first there is)
    font_style first = "";
    font_style regular = "";
    for (int32 i = 0; i < count; i++) {
        font_style each;
        uint32 flags;
        if (get_font_style(name, i, &each, &flags) != B_OK)
            continue;
        if (!style.empty() && style == each) {
            font->SetFamilyAndStyle(name, each);
            return true;
        }
        if (i == 0)
            strlcpy(first, each, sizeof(first));
        if (strcmp(each, "Regular") == 0 || strcmp(each, "Roman") == 0 || strcmp(each, "Book") == 0)
            strlcpy(regular, each, sizeof(regular));
    }
    font->SetFamilyAndStyle(name, regular[0] != '\0' ? regular : first);
    return true;
}


// a menu item that shows its label in the font that it stands for
class FontItem : public BMenuItem {
public:
    FontItem(const char* label, const BFont& font, BMessage* message)
        :
        BMenuItem(label, message),
        fFont(font)
    {
    }

    FontItem(BMenu* submenu, const BFont& font, BMessage* message)
        :
        BMenuItem(submenu, message),
        fFont(font)
    {
    }

protected:
    virtual void GetContentSize(float* width, float* height)
    {
        font_height measured;
        fFont.GetHeight(&measured);
        *width = ceilf(fFont.StringWidth(Label()));
        *height = ceilf(measured.ascent + measured.descent + measured.leading);
    }

    virtual void DrawContent()
    {
        font_height measured;
        fFont.GetHeight(&measured);
        BMenu* menu = Menu();
        menu->PushState();
        menu->SetFont(&fFont, B_FONT_FAMILY_AND_STYLE | B_FONT_SIZE);
        const BPoint at = ContentLocation();
        menu->DrawString(Label(), BPoint(at.x, at.y + ceilf(measured.ascent)));
        menu->PopState();
    }

private:
    BFont fFont;
};


static BMessage* FontMessage(const char* family, const char* style)
{
    BMessage* message = new BMessage(kMsgFont);
    message->AddString("family", family);
    message->AddString("style", style);
    return message;
}


// a family with its styles in a submenu; choosing the family itself takes its regular style
static BMenuItem* FamilyItem(const char* family, const char* label)
{
    font_family name;
    strlcpy(name, family, sizeof(name));
    const int32 count = count_font_styles(name);
    if (count <= 0)
        return NULL;
    BFont font(be_plain_font);
    ShojiSetFont(&font, family, "");
    BMenu* styles = new BMenu(label);
    for (int32 i = 0; i < count; i++) {
        font_style style;
        uint32 flags;
        if (get_font_style(name, i, &style, &flags) != B_OK)
            continue;
        BFont each(be_plain_font);
        each.SetFamilyAndStyle(name, style);
        const bool regular = strcmp(style, "Regular") == 0 || strcmp(style, "Roman") == 0 || strcmp(style, "Book") == 0;
        styles->AddItem(new FontItem(style, each, FontMessage(family, regular ? "" : style)));
    }
    return new FontItem(styles, font, FontMessage(family, ""));
}


BPopUpMenu* ShojiFontControl::_FontMenu(const std::vector<std::string>& suggested)
{
    BPopUpMenu* menu = new BPopUpMenu("font", false, false);
    menu->AddItem(new BMenuItem(B_TRANSLATE("As usual"), FontMessage("", "")));
    BMenu* preferred = new BMenu(B_TRANSLATE("Suggested" B_UTF8_ELLIPSIS));
    for (const std::string& family : suggested) {
        if (BMenuItem* item = FamilyItem(family.c_str(), family.c_str()))
            preferred->AddItem(item);
    }
    if (preferred->CountItems() > 0)
        menu->AddItem(preferred);
    else
        delete preferred;
    menu->AddSeparatorItem();
    const int32 count = count_font_families();
    for (int32 i = 0; i < count; i++) {
        font_family family;
        uint32 flags;
        if (get_font_family(i, &family, &flags) != B_OK)
            continue;
        if (BMenuItem* item = FamilyItem(family, family))
            menu->AddItem(item);
    }
    return menu;
}


ShojiFontControl::ShojiFontControl(const char* name, const std::vector<std::string>& suggested, BMessage* message)
    :
    BGroupView(name, B_VERTICAL, B_USE_SMALL_SPACING),
    fMessage(message),
    fSize(0)
{
    fFonts = _FontMenu(suggested);
    fSizes = new BPopUpMenu("size");
    for (size_t i = 0; i <= sizeof(kSizes) / sizeof(kSizes[0]); i++) {
        const int size = i == 0 ? 0 : kSizes[i - 1];
        BMessage* chosen = new BMessage(kMsgSize);
        chosen->AddInt32("size", size);
        fSizes->AddItem(new BMenuItem(size == 0 ? B_TRANSLATE("As usual") : std::to_string(size).c_str(), chosen));
    }
    fFontField = new BMenuField("font:menu", NULL, fFonts);
    fSizeField = new BMenuField("size:menu", NULL, fSizes);
    fSample = new BStringView("sample", B_TRANSLATE("The quick brown fox jumps over the lazy dog."));
    fSample->SetTruncation(B_TRUNCATE_END);
    fSample->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 8, B_SIZE_UNSET));
    fSample->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));

    fLine = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
    fLine->GroupLayout()->SetInsets(0, 0, 0, 0);
    fLine->GroupLayout()->AddView(fFontField);
    fLine->GroupLayout()->AddView(fSizeField);
    GroupLayout()->SetInsets(0, 0, 0, 0);
    GroupLayout()->AddView(fLine);
    GroupLayout()->AddView(fSample);
    _Show();
}


ShojiFontControl::~ShojiFontControl()
{
    delete fMessage;
}


void ShojiFontControl::SetValue(const std::string& value)
{
    const size_t first = value.find('|');
    const size_t second = first == std::string::npos ? std::string::npos : value.find('|', first + 1);
    fFamily = value.substr(0, first);
    fStyle = second == std::string::npos ? std::string() : value.substr(first + 1, second - first - 1);
    fSize = second == std::string::npos ? 0 : atoi(value.c_str() + second + 1);
    _Show();
}


std::string ShojiFontControl::Value() const
{
    return fFamily + "|" + fStyle + "|" + (fSize > 0 ? std::to_string(fSize) : std::string());
}


// the menus and the sample show the value
void ShojiFontControl::_Show()
{
    std::string label = fFamily.empty() ? B_TRANSLATE("As usual") : fFamily;
    if (!fStyle.empty())
        label += " " + fStyle;
    BFont font(be_plain_font);
    if (!fFamily.empty() && !ShojiSetFont(&font, fFamily, fStyle))
        label += B_TRANSLATE(" (not installed)");
    if (fSize > 0)
        font.SetSize(fSize);
    if (fFonts->Superitem() != NULL)
        fFonts->Superitem()->SetLabel(label.c_str());
    bool found = false;
    for (int32 i = 0; i < fSizes->CountItems(); i++) {
        BMenuItem* item = fSizes->ItemAt(i);
        const bool marked = item->Message()->GetInt32("size", 0) == fSize;
        item->SetMarked(marked);
        found = found || marked;
    }
    // (a size that the menu does not have is shown as it is)
    if (!found && fSizes->Superitem() != NULL)
        fSizes->Superitem()->SetLabel(std::to_string(fSize).c_str());
    fSample->SetFont(&font);
    fSample->InvalidateLayout();
    fSample->Invalidate();
}


void ShojiFontControl::SetEnabled(bool enabled)
{
    fFontField->SetEnabled(enabled);
    fSizeField->SetEnabled(enabled);
}


void ShojiFontControl::AddButton(BButton* button)
{
    fButtons.push_back(button);
    fLine->GroupLayout()->AddView(button);
}


void ShojiFontControl::SetTarget(BHandler* target)
{
    fTarget = BMessenger(target);
    for (BButton* button : fButtons)
        button->SetTarget(target);
}


// the items of a menu and of its submenus send to one handler
static void TargetItems(BMenu* menu, BHandler* target)
{
    for (int32 i = 0; i < menu->CountItems(); i++) {
        BMenuItem* item = menu->ItemAt(i);
        item->SetTarget(target);
        if (item->Submenu() != NULL)
            TargetItems(item->Submenu(), target);
    }
}


void ShojiFontControl::AttachedToWindow()
{
    BGroupView::AttachedToWindow();
    TargetItems(fFonts, this);
    TargetItems(fSizes, this);
}


void ShojiFontControl::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kMsgFont:
            fFamily = message->GetString("family", "");
            fStyle = message->GetString("style", "");
            break;
        case kMsgSize:
            fSize = message->GetInt32("size", 0);
            break;
        default:
            BGroupView::MessageReceived(message);
            return;
    }
    _Show();
    if (fMessage != NULL) {
        BMessage changed(*fMessage);
        changed.AddString("value", Value().c_str());
        fTarget.SendMessage(&changed);
    }
}
