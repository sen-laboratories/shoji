/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiTableControl.h"
#include "ShojiContextMenu.h"
#include "ShojiStateIcon.h"

#include <ControlLook.h>
#include <Bitmap.h>
#include <Catalog.h>
#include <Cursor.h>
#include <Handler.h>
#include <ListItem.h>
#include <ListView.h>
#include <MessageRunner.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <ScrollBar.h>
#include <ScrollView.h>
#include <String.h>
#include <TextView.h>
#include <Url.h>
#include <Window.h>

#include <algorithm>
#include <map>
#include <math.h>
#include <string.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiTableControl"

namespace {

const float kPadding = 8;
const int32 kVisibleRows = 8;
const int32 kMinimumRows = 2;
const uint32 kEditorDone = 'TBed';          // the text field over a cell is finished: serial, keep, refocus

float RowHeight()
{
    font_height height;
    be_plain_font->GetHeight(&height);
    return ceilf(height.ascent + height.descent + height.leading) + 8;
}

}   // namespace


// #pragma mark - the field that replaces a text cell


/** The text field over a text cell. Enter and Tab keep what was typed, Escape takes it back, and so does leaving the field: the value is kept (what a field of a form does). */
class ShojiTableEditor : public BTextView {
public:
    ShojiTableEditor(ShojiTableControl* table, int32 serial)
        :
        BTextView("table editor", B_WILL_DRAW),
        fTable(table),
        fSerial(serial),
        fDone(false)
    {
        SetWordWrap(false);
        SetViewUIColor(B_DOCUMENT_BACKGROUND_COLOR);
        SetLowUIColor(B_DOCUMENT_BACKGROUND_COLOR);
        SetStylable(false);
    }

    virtual void KeyDown(const char* bytes, int32 numBytes)
    {
        if (numBytes == 1 && (bytes[0] == B_RETURN || bytes[0] == B_ESCAPE || bytes[0] == B_TAB)) {
            Finish(bytes[0] != B_ESCAPE, true);
            return;
        }
        BTextView::KeyDown(bytes, numBytes);
    }

    virtual void MakeFocus(bool focus = true)
    {
        BTextView::MakeFocus(focus);
        if (!focus && !IsHidden())
            Finish(true, false);
    }

    virtual void Draw(BRect updateRect)
    {
        BTextView::Draw(updateRect);
        SetHighUIColor(B_CONTROL_BORDER_COLOR);
        StrokeRect(Bounds());
    }

private:
    // (told by a message: the field is taken away by the table, not while it runs)
    void Finish(bool keep, bool refocus)
    {
        if (fDone)
            return;
        fDone = true;
        BMessage done(kEditorDone);
        done.AddInt32("serial", fSerial);
        done.AddBool("keep", keep);
        done.AddBool("refocus", refocus);
        BMessenger(fTable).SendMessage(&done);
    }

    ShojiTableControl*  fTable;
    int32               fSerial;
    bool                fDone;
};


// #pragma mark - the rows


const uint32 kMsgSpin = 'TBsp';
const uint32 kMsgAddRow = 'TBad';         // New of the context menu
const uint32 kMsgRemoveRow = 'TBrm';      // and Delete

/** A spinner of eight dots in a ring that fade, the strongest one in front and the ones behind it fainter, moving on a step at a time: in the box, in the color of the text. */
static void
DrawSpinner(BView* view, BRect box, int32 step, rgb_color ink)
{
    const BPoint center((box.left + box.right) / 2, (box.top + box.bottom) / 2);
    const float outer = std::min(box.Width(), box.Height()) / 2;
    const float ring = outer * 0.66f;
    const float dot = std::max(1.0f, outer * 0.24f);
    view->SetDrawingMode(B_OP_ALPHA);
    view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
    for (int32 spoke = 0; spoke < 8; spoke++) {
        const float angle = (float)spoke * (float)M_PI / 4;
        const int32 behind = ((step - spoke) % 8 + 8) % 8;			// (0: the one in front, the others the older the fainter)
        rgb_color color = ink;
        color.alpha = (uint8)(255 - behind * 30);
        view->SetHighColor(color);
        view->FillEllipse(BPoint(center.x + sinf(angle) * ring, center.y - cosf(angle) * ring), dot, dot);
    }
    view->SetDrawingMode(B_OP_COPY);
}


/** A row of the list: draws the cells, each as the control that it stands for but that cannot be used. */
/** The icons of the states, made once for a size (they are drawn for every cell and every redraw). */
static const BBitmap*
StateIconFor(const std::string& state, float size)
{
    static std::map<std::pair<std::string, int>, BBitmap*> icons;
    const std::pair<std::string, int> key(state, (int)size);
    auto found = icons.find(key);
    if (found == icons.end())
        found = icons.insert(std::make_pair(key, ShojiStateIcon(state, size))).first;
    return found->second;
}


/** `https://www.example.org/a/b` -> `example.org` */
static std::string LinkLabel(const std::string& address)
{
    const size_t scheme = address.find("://");
    if (scheme == std::string::npos)
        return address;
    const std::string host = address.substr(scheme + 3, address.find('/', scheme + 3) - scheme - 3);
    return host.compare(0, 4, "www.") == 0 ? host.substr(4) : host;
}


class ShojiTableRowItem : public BListItem {
public:
    ShojiTableRowItem(ShojiTableControl* table) : BListItem(), fTable(table) {}

    virtual void Update(BView* owner, const BFont* font)
    {
        BListItem::Update(owner, font);
        SetHeight(RowHeight());
    }

    virtual void DrawItem(BView* owner, BRect frame, bool complete)
    {
        const rgb_color background = IsSelected() ? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR) : ui_color(B_LIST_BACKGROUND_COLOR);
        const rgb_color text = IsSelected() ? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR) : ui_color(B_LIST_ITEM_TEXT_COLOR);
        owner->SetHighColor(background);
        owner->FillRect(frame);

        // (the index is where the row is in the list: the rows are the items, in order)
        const BListView* list = dynamic_cast<BListView*>(owner);
        const int32 index = list != NULL ? list->IndexOf(this) : -1;
        if (index < 0 || index >= fTable->CountRows())
            return;
        const ShojiTableControl::Row& row = fTable->fRows[index];
        const std::vector<float> edges = fTable->ColumnEdges(owner->Bounds().Width() + 1);

        font_height height;
        owner->GetFontHeight(&height);
        const float baseline = frame.top + (frame.Height() - (height.ascent + height.descent)) / 2 + height.ascent;

        for (size_t c = 0; c < row.size() && c < fTable->fColumns.size(); c++) {
            const ShojiTableControl::Cell& cell = row[c];
            const bool usable = fTable->_CanChange(index, (int32)c);
            BRect area(frame.left + edges[c], frame.top, frame.left + edges[c + 1] - 1, frame.bottom);

            switch (cell.kind) {
                case ShojiTableControl::kBool:
                {
                    const float size = ceilf(height.ascent + height.descent);
                    BRect box(0, 0, size, size);
                    const float left = fTable->IsCentered((int32)c) ? floorf((area.Width() - size) / 2) : kPadding - 2;
                    box.OffsetTo(area.left + left, frame.top + floorf((frame.Height() - size) / 2));
                    uint32 flags = 0;
                    if (cell.text == "true")
                        flags |= BControlLook::B_ACTIVATED;
                    if (!usable)
                        flags |= BControlLook::B_DISABLED;
                    be_control_look->DrawCheckBox(owner, box, area, background, flags);
                    break;
                }
                case ShojiTableControl::kChoice:
                {
                    BRect field = area.InsetByCopy(3, 2);
                    const float room = field.Width() - kPadding - 24;       // (DrawMenuFieldBackground() takes its frame off `field`)
                    uint32 flags = usable ? 0 : BControlLook::B_DISABLED;
                    if (fTable->fOpenRow == index && fTable->fOpenColumn == (int32)c)
                        flags |= BControlLook::B_ACTIVATED;
                    const rgb_color base = ui_color(B_CONTROL_BACKGROUND_COLOR);
                    be_control_look->DrawMenuFieldBackground(owner, field, area, base, true, flags);
                    std::string shown = cell.text;
                    for (const ShojiTableControl::Choice& choice : cell.choices) {
                        if (choice.value == cell.text)
                            shown = choice.label;
                    }
                    BString label(shown.c_str());
                    owner->TruncateString(&label, B_TRUNCATE_END, room);
                    const rgb_color ink = ui_color(B_CONTROL_TEXT_COLOR);
                    owner->SetHighColor(usable ? ink : tint_color(ink, B_LIGHTEN_2_TINT));
                    owner->SetLowColor(base);
                    owner->DrawString(label.String(), BPoint(field.left + kPadding, baseline));
                    break;
                }
                case ShojiTableControl::kLink:
                {
                    if (cell.text.empty())
                        break;
                    BString label(cell.action ? cell.text.c_str() : LinkLabel(cell.text).c_str());
                    owner->TruncateString(&label, B_TRUNCATE_END, area.Width() - 2 * kPadding);
                    owner->SetHighColor(IsSelected() ? text : ui_color(B_LINK_TEXT_COLOR));
                    owner->SetLowColor(background);
                    owner->DrawString(label.String(), BPoint(area.left + kPadding, baseline));
                    const float under = baseline + 1;
                    owner->StrokeLine(BPoint(area.left + kPadding, under), BPoint(area.left + kPadding + owner->StringWidth(label.String()), under));
                    break;
                }
                default:
                {
                    // (work is going on for the row: a spinner after the text, so that the text does not move when it comes and goes)
                    float left = area.left + kPadding;
                    const float spinnerSize = ceilf(height.ascent + height.descent) - 2;
                    // (the icon of the state before the text)
                    if (!cell.state.empty()) {
                        const float iconSize = ceilf(height.ascent + height.descent) + 2;
                        if (const BBitmap* icon = StateIconFor(cell.state, iconSize)) {
                            owner->SetDrawingMode(B_OP_ALPHA);
                            owner->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
                            owner->DrawBitmap(icon, BPoint(left, frame.top + floorf((frame.Height() - iconSize) / 2)));
                            owner->SetDrawingMode(B_OP_COPY);
                            left += iconSize + 4;
                        }
                    }
                    BString label(cell.text.c_str());
                    owner->TruncateString(&label, B_TRUNCATE_END, area.right - left - kPadding - (cell.busy ? spinnerSize + 6 : 0));
                    owner->SetHighColor(usable || !cell.editable ? text : tint_color(text, B_LIGHTEN_2_TINT));
                    owner->SetLowColor(background);
                    owner->DrawString(label.String(), BPoint(left, baseline));
                    if (cell.busy) {
                        const float x = left + owner->StringWidth(label.String()) + 6;
                        const float top = frame.top + floorf((frame.Height() - spinnerSize) / 2);
                        DrawSpinner(owner, BRect(x, top, x + spinnerSize, top + spinnerSize), fTable->SpinStep(), text);
                    }
                    break;
                }
            }

            // the cell that the keys use
            if (IsSelected() && fTable->fColumn == (int32)c && owner->IsFocus() && fTable->_CanChange(index, (int32)c)) {
                owner->SetHighColor(ui_color(B_KEYBOARD_NAVIGATION_COLOR));
                owner->StrokeRect(area.InsetByCopy(1, 1));
            }
        }
        owner->SetLowColor(ui_color(B_LIST_BACKGROUND_COLOR));
    }

private:
    ShojiTableControl*  fTable;
};


static bool IsWebAddress(const std::string& address)
{
    return address.compare(0, 8, "https://") == 0 || address.compare(0, 7, "http://") == 0;
}


/** The list: a click uses the cell that it is on, and the arrows go from cell to cell. A table that can be reordered has its rows dragged. */
class ShojiTableList : public BListView {
public:
    ShojiTableList(ShojiTableControl* table) : BListView("table rows", B_SINGLE_SELECTION_LIST), fTable(table) {}

    virtual void FrameResized(float width, float height)
    {
        BListView::FrameResized(width, height);
        // (the columns follow the width: every row is drawn again, not only what became visible)
        Invalidate();
    }

    virtual void MouseDown(BPoint where)
    {
        fTable->_EndEdit(true, false);
        const int32 index = IndexOf(where);
        // (a right click selects and offers what can be done: it never uses the cell that it is on)
        const BMessage* current = Window()->CurrentMessage();
        if (current != NULL && (current->GetInt32("buttons", 0) & B_SECONDARY_MOUSE_BUTTON) != 0) {
            MakeFocus(true);
            if (index >= 0)
                Select(index);
            else
                DeselectAll();
            fTable->_ShowMenu(ConvertToScreen(where));
            return;
        }
        if (index < 0) {
            BListView::MouseDown(where);
            return;
        }
        MakeFocus(true);
        if (!IsItemSelected(index))
            Select(index);
        const int32 column = fTable->ColumnAt(where.x, Bounds().Width() + 1);
        // (a double click on a cell that only shows opens the row)
        const ShojiTableControl::Cell* clicked = fTable->CellAt(index, column);
        // (beside the text of a link the click only selects the row)
        if (clicked != NULL && clicked->kind == ShojiTableControl::kLink && !fTable->_OnLink(index, column, where.x))
            return;
        if (clicked != NULL && clicked->kind != ShojiTableControl::kLink && !fTable->_CanChange(index, column)
            && Window()->CurrentMessage() != NULL && Window()->CurrentMessage()->GetInt32("clicks", 1) == 2 && fTable->Invoke(index))
            return;
        if (fTable->IsReorderable() && fTable->fEditable) {
            // (a click is used when the button is let go, a move with the button down is a drag of the row)
            fPressRow = index;
            fPressColumn = column;
            fPressPoint = where;
            SetMouseEventMask(B_POINTER_EVENTS, B_NO_POINTER_HISTORY);
            return;
        }
        if (column >= 0)
            fTable->_ClickCell(index, column);
    }

    virtual void MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage)
    {
        if (dragMessage != NULL && _IsRowDrag(dragMessage)) {
            // (a row is over the list: the line shows where it would go, and the list scrolls when the row is near its end)
            if (transit == B_EXITED_VIEW) {
                _ShowInsertion(-1);
            } else {
                _ShowInsertion(_InsertionAt(where.y));
                _ScrollNear(where.y);
            }
            return;
        }
        if (fPressRow >= 0) {
            BPoint moved = where - fPressPoint;
            if (fabsf(moved.x) + fabsf(moved.y) > 4) {
                const int32 row = fPressRow;
                fPressRow = -1;
                _BeginDrag(row);
            }
            return;
        }
        // (the tool tip of the cell that the pointer is on: the longer text of a status)
        std::string tip;
        if (transit != B_EXITED_VIEW) {
            const int32 row = IndexOf(where);
            const ShojiTableControl::Cell* cell = row >= 0 ? fTable->CellAt(row, fTable->ColumnAt(where.x, Bounds().Width() + 1)) : NULL;
            if (cell != NULL)
                tip = cell->detail;
        }
        // (the cursor of a link over one)
        const int32 over = transit != B_EXITED_VIEW ? IndexOf(where) : -1;
        BCursor cursor(over >= 0 && fTable->_OnLink(over, fTable->ColumnAt(where.x, Bounds().Width() + 1), where.x) ? B_CURSOR_ID_FOLLOW_LINK
            : B_CURSOR_ID_SYSTEM_DEFAULT);
        SetViewCursor(&cursor);
        if (tip != fTip) {
            fTip = tip;
            SetToolTip(fTip.empty() ? (const char*)NULL : fTip.c_str());
        }
        BListView::MouseMoved(where, transit, dragMessage);
    }

    virtual void MouseUp(BPoint where)
    {
        if (fPressRow >= 0) {
            const int32 row = fPressRow;
            const int32 column = fPressColumn;
            fPressRow = -1;
            if (IndexOf(where) == row && fTable->ColumnAt(where.x, Bounds().Width() + 1) == column && column >= 0) {
                const ShojiTableControl::Cell* cell = fTable->CellAt(row, column);
                if (cell == NULL || cell->kind != ShojiTableControl::kLink || fTable->_OnLink(row, column, where.x))
                    fTable->_ClickCell(row, column);
            }
            return;
        }
        BListView::MouseUp(where);
    }

    virtual void MessageReceived(BMessage* message)
    {
        if (message->what == kRowDragMessage && message->WasDropped() && _IsRowDrag(message)) {
            int32 row = -1;
            if (message->FindInt32("shoji:row", &row) == B_OK) {
                const BPoint where = ConvertFromScreen(message->DropPoint());
                const int32 before = _InsertionAt(where.y);
                _ShowInsertion(-1);
                fTable->MoveRow(row, before);
            }
            return;
        }
        BListView::MessageReceived(message);
    }

    virtual void Draw(BRect updateRect)
    {
        BListView::Draw(updateRect);
        if (fInsertion >= 0) {
            SetHighColor(ui_color(B_KEYBOARD_NAVIGATION_COLOR));
            const float y = fInsertion * RowHeight();
            FillRect(BRect(Bounds().left, y - 1, Bounds().right, y));
        }
    }

    virtual void KeyDown(const char* bytes, int32 numBytes)
    {
        if (numBytes == 1 && fTable->IsReorderable() && fTable->fEditable && (modifiers() & B_CONTROL_KEY) != 0
                && (bytes[0] == B_UP_ARROW || bytes[0] == B_DOWN_ARROW)) {
            // (Ctrl and an arrow: the row goes up or down by one)
            const int32 row = CurrentSelection();
            if (row >= 0)
                fTable->MoveRow(row, bytes[0] == B_UP_ARROW ? row - 1 : row + 2);
            return;
        }
        if (numBytes == 1) {
            switch (bytes[0]) {
                case B_LEFT_ARROW:
                    fTable->_MoveColumn(-1);
                    return;
                case B_RIGHT_ARROW:
                    fTable->_MoveColumn(1);
                    return;
                case B_SPACE:
                case B_RETURN:
                    fTable->_UseCurrentCell();
                    return;
            }
            // (as in the other lists: Insert and + add, Delete removes; a key with Control is none of these, Control-E is the byte of Insert)
            if ((modifiers() & (B_COMMAND_KEY | B_CONTROL_KEY)) == 0) {
                switch (bytes[0]) {
                    case B_INSERT:
                    case '+':
                        if (fTable->AddRow())
                            return;
                        break;
                    case B_DELETE:
                    case B_BACKSPACE:
                    case '-':
                        if (fTable->RemoveRow())
                            return;
                        break;
                }
            }
        }
        BListView::KeyDown(bytes, numBytes);
    }

    virtual void SelectionChanged()
    {
        BListView::SelectionChanged();
        fTable->_FixColumn();
        fTable->_TellSelection();
    }

    virtual void MakeFocus(bool focus = true)
    {
        BListView::MakeFocus(focus);
        const int32 selected = CurrentSelection();
        if (selected >= 0)
            InvalidateItem(selected);
    }

    virtual bool InitiateDrag(BPoint, int32, bool) { return false; }

private:
    bool _IsRowDrag(const BMessage* message) const
    {
        return message->what == kRowDragMessage && strcmp(message->GetString("shoji:table", ""), fTable->Name()) == 0;
    }

    /** the place between rows (0 before the first, the number of rows after the last) that is nearest to a height */
    int32 _InsertionAt(float y) const
    {
        const int32 place = (int32)floorf((y + RowHeight() / 2) / RowHeight());
        return std::max<int32>(0, std::min(place, CountItems()));
    }

    void _ShowInsertion(int32 place)
    {
        if (place == fInsertion)
            return;
        fInsertion = place;
        Invalidate();
    }

    void _ScrollNear(float y)
    {
        BScrollBar* bar = ScrollBar(B_VERTICAL);
        if (bar == NULL)
            return;
        const BRect bounds = Bounds();
        if (y < bounds.top + RowHeight() * 0.6f)
            bar->SetValue(bar->Value() - RowHeight() / 2);
        else if (y > bounds.bottom - RowHeight() * 0.6f)
            bar->SetValue(bar->Value() + RowHeight() / 2);
    }

    /** the row is dragged: a message that says which (the table and the row, and the text of the first cell for a drop in a text field), with the outline of the row */
    void _BeginDrag(int32 row)
    {
        BMessage drag(kRowDragMessage);
        drag.AddString("shoji:table", fTable->Name());
        drag.AddInt32("shoji:row", row);
        if (row >= 0 && row < fTable->CountRows() && !fTable->fRows[row].empty())
            drag.AddString("text/plain", fTable->fRows[row][0].text.c_str());
        DragMessage(&drag, ItemFrame(row), this);
    }

    ShojiTableControl*  fTable;
    int32               fPressRow = -1;
    std::string         fTip;               ///< the tool tip that is set now (the detail of the cell under the pointer)
    int32               fPressColumn = -1;
    BPoint              fPressPoint;
    int32               fInsertion = -1;
};


/** The titles of the columns. */
class ShojiTableHeader : public BView {
public:
    ShojiTableHeader(ShojiTableControl* table) : BView("table header", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE), fTable(table)
    {
        SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
        SetExplicitMinSize(BSize(B_SIZE_UNSET, RowHeight()));
        SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, RowHeight()));
        SetExplicitPreferredSize(BSize(B_SIZE_UNSET, RowHeight()));
    }

    virtual void Draw(BRect updateRect)
    {
        const rgb_color base = ui_color(B_PANEL_BACKGROUND_COLOR);
        BRect rect = Bounds();

        // (the cells begin where the list does: the scroll view has a border)
        const float origin = ConvertFromScreen(fTable->fList->ConvertToScreen(BPoint(0, 0))).x;
        const std::vector<float> edges = fTable->ColumnEdges(fTable->fList->Bounds().Width() + 1);
        const size_t count = std::min(fTable->fColumns.size(), edges.size() - 1);

        // a title for each column in a bar of its own, as the header of a column list view has them: a divider after each (the last reaches to the end of the bar)
        for (size_t c = 0; c < count; c++) {
            BRect cell = rect;
            cell.left = c == 0 ? rect.left : origin + edges[c];
            cell.right = c + 1 == count ? rect.right : origin + edges[c + 1] - 1;
            uint32 borders = BControlLook::B_TOP_BORDER | BControlLook::B_BOTTOM_BORDER | BControlLook::B_RIGHT_BORDER;
            if (c == 0)
                borders |= BControlLook::B_LEFT_BORDER;
            be_control_look->DrawButtonBackground(this, cell, updateRect, base, 0, borders);
        }
        if (count == 0)
            be_control_look->DrawButtonBackground(this, rect, updateRect, base, 0, BControlLook::B_ALL_BORDERS);

        font_height height;
        GetFontHeight(&height);
        const float baseline = rect.top + (rect.Height() - (height.ascent + height.descent)) / 2 + height.ascent;
        SetHighColor(ui_color(B_PANEL_TEXT_COLOR));
        SetLowColor(base);
        for (size_t c = 0; c < count; c++) {
            BString label(fTable->fColumns[c].c_str());
            const float width = edges[c + 1] - edges[c];
            TruncateString(&label, B_TRUNCATE_END, width - kPadding);
            // (a column of check boxes has its title over them)
            const bool centered = fTable->IsCentered((int32)c);
            const float x = centered ? origin + edges[c] + std::max(2.0f, floorf((width - StringWidth(label.String())) / 2))
                : origin + edges[c] + kPadding;
            DrawString(label.String(), BPoint(x, baseline));
        }
    }

    // a divider can be dragged: the column before it gets the width
    virtual void MouseDown(BPoint where)
    {
        fDragging = _DividerAt(where);
        if (fDragging < 0)
            return;
        fTable->_EndEdit(true, false);
        const std::vector<float> edges = fTable->ColumnEdges(fTable->fList->Bounds().Width() + 1);
        fStartX = where.x;
        fStartWidth = edges[fDragging + 1] - edges[fDragging];
        SetMouseEventMask(B_POINTER_EVENTS, B_NO_POINTER_HISTORY);
    }

    virtual void MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage)
    {
        if (fDragging >= 0) {
            fTable->ResizeColumn(fDragging, fStartWidth + (where.x - fStartX));
            return;
        }
        const bool over = transit != B_EXITED_VIEW && _DividerAt(where) >= 0;
        if (over != fOverDivider) {
            fOverDivider = over;
            if (over) {
                BCursor cursor(B_CURSOR_ID_RESIZE_EAST_WEST);
                SetViewCursor(&cursor);
            } else {
                SetViewCursor(B_CURSOR_SYSTEM_DEFAULT);
            }
        }
    }

    virtual void MouseUp(BPoint)
    {
        fDragging = -1;
    }

private:
    int32 _DividerAt(BPoint where) const
    {
        const float origin = ConvertFromScreen(fTable->fList->ConvertToScreen(BPoint(0, 0))).x;
        return fTable->DividerAt(where.x - origin, fTable->fList->Bounds().Width() + 1);
    }

    ShojiTableControl*  fTable;
    int32               fDragging = -1;
    float               fStartX = 0;
    float               fStartWidth = 0;
    bool                fOverDivider = false;
};


// #pragma mark - ShojiTableControl


ShojiTableControl::ShojiTableControl(const char* name)
    :
    BGroupView(name, B_VERTICAL, 0),
    fFlexible(-1),
    fShared(false),
    fColumn(0),
    fMessage(NULL),
    fSelectionMessage(NULL),
    fInvocationMessage(NULL),
    fAddMessage(NULL),
    fRemoveMessage(NULL),
    fEditable(true),
    fReorderable(false),
    fSpinTimer(NULL),
    fSpinStep(0),
    fHeader(NULL),
    fList(NULL),
    fScroll(NULL),
    fEditor(NULL),
    fEditRow(-1),
    fEditColumn(-1),
    fEditSerial(0),
    fOpenRow(-1),
    fOpenColumn(-1)
{
    fHeader = new ShojiTableHeader(this);
    fList = new ShojiTableList(this);
    fScroll = new BScrollView("table scroll", fList, 0, false, true, B_FANCY_BORDER);
    GroupLayout()->AddView(fHeader);
    GroupLayout()->AddView(fScroll);
    SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
}


ShojiTableControl::~ShojiTableControl()
{
    delete fSpinTimer;
    delete fMessage;
    delete fSelectionMessage;
    delete fInvocationMessage;
    delete fAddMessage;
    delete fRemoveMessage;
}


void ShojiTableControl::SetColumns(const std::vector<std::string>& labels)
{
    fColumns = labels;
    _Measure();
}


void ShojiTableControl::SetRows(const std::vector<Row>& rows)
{
    _EndEdit(false, false);

    const int32 selected = fList->CurrentSelection();
    BScrollBar* bar = fScroll->ScrollBar(B_VERTICAL);
    const float scrolled = bar != NULL ? bar->Value() : 0;
    fRows = rows;
    _Measure();

    while (BListItem* item = fList->RemoveItem((int32)0))
        delete item;
    for (size_t i = 0; i < fRows.size(); i++)
        fList->AddItem(new ShojiTableRowItem(this));
    if (selected >= 0 && selected < fList->CountItems())
        fList->Select(selected);
    _FixColumn();
    if (bar != NULL)
        bar->SetValue(scrolled);
    fHeader->Invalidate();
    fList->Invalidate();

    // as high as its rows need, up to a number of them, then it scrolls
    const int32 shown = std::max(kMinimumRows, std::min((int32)fRows.size(), kVisibleRows));
    float width = 0;
    for (float w : fWidths)
        width += w;
    const float height = shown * RowHeight() + 4;
    // (a scroll bar only while there is something to scroll: a scroll view keeps the room of its bar, so it is made again)
    const bool scrolls = (int32)fRows.size() > kVisibleRows;
    if (scrolls != (fScroll->ScrollBar(B_VERTICAL) != NULL)) {
        fScroll->SetTarget(NULL);
        GroupLayout()->RemoveView(fScroll);
        delete fScroll;
        fScroll = new BScrollView("table scroll", fList, 0, false, scrolls, B_FANCY_BORDER);
        GroupLayout()->AddView(fScroll);
    }
    if (scrolls)
        width += B_V_SCROLL_BAR_WIDTH;
    // (the window can be made narrower than the columns like to be: texts are cut, a menu keeps the room for its choices)
    float narrowest = scrolls ? B_V_SCROLL_BAR_WIDTH : 0;
    for (float w : fLeast)
        narrowest += w;
    const float least = std::min(width, std::max(ceilf(narrowest), be_plain_font->StringWidth("M") * 20));
    fScroll->SetExplicitMinSize(BSize(least + 4, height));
    fScroll->SetExplicitPreferredSize(BSize(width + 4, height));
    fScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, height));
    InvalidateLayout();
    _UpdateSpinner();
}


void ShojiTableControl::SetRowCommands(BMessage* add, BMessage* remove)
{
    delete fAddMessage;
    delete fRemoveMessage;
    fAddMessage = add;
    fRemoveMessage = remove;
}


bool ShojiTableControl::AddRow()
{
    if (fAddMessage == NULL || !fEditable || !fTarget.IsValid())
        return false;
    _EndEdit(true, false);
    BMessage message(*fAddMessage);
    return fTarget.SendMessage(&message) == B_OK;
}


bool ShojiTableControl::RemoveRow()
{
    if (fRemoveMessage == NULL || !fEditable || !fTarget.IsValid() || SelectedRow() < 0)
        return false;
    _EndEdit(false, false);
    BMessage message(*fRemoveMessage);
    return fTarget.SendMessage(&message) == B_OK;
}


// the menu of the table: the same entries as the menus of the other lists, greyed where they cannot be done
void ShojiTableControl::_ShowMenu(BPoint screenWhere)
{
    if ((fAddMessage == NULL && fRemoveMessage == NULL) || shoji::ContextMenu::IsOpen())
        return;
    shoji::ContextMenu* menu = new shoji::ContextMenu("rows");
    BMenuItem* add = new BMenuItem(B_TRANSLATE("New"), new BMessage(kMsgAddRow));
    add->SetEnabled(fEditable && fAddMessage != NULL);
    menu->AddItem(add);
    BMenuItem* remove = new BMenuItem(B_TRANSLATE("Delete"), new BMessage(kMsgRemoveRow));
    remove->SetEnabled(fEditable && fRemoveMessage != NULL && SelectedRow() >= 0);
    menu->AddItem(remove);
    menu->SetTargetForItems(this);
    menu->Open(screenWhere);
}


bool ShojiTableControl::_OnLink(int32 row, int32 column, float x) const
{
    const Cell* cell = CellAt(row, column);
    if (cell == NULL || cell->kind != kLink || cell->text.empty())
        return false;
    const std::vector<float> edges = ColumnEdges(fList->Bounds().Width() + 1);
    if (column < 0 || column + 1 >= (int32)edges.size())
        return false;
    const std::string label = cell->action ? cell->text : LinkLabel(cell->text);
    const float width = std::min(be_plain_font->StringWidth(label.c_str()), edges[column + 1] - edges[column] - 2 * kPadding);
    return x >= edges[column] + kPadding - 2 && x <= edges[column] + kPadding + width + 2;
}


void ShojiTableControl::SetMessage(BMessage* message)
{
    delete fMessage;
    fMessage = message;
}


void ShojiTableControl::SetSelectionMessage(BMessage* message)
{
    delete fSelectionMessage;
    fSelectionMessage = message;
}


void ShojiTableControl::_TellSelection()
{
    if (fSelectionMessage == NULL || !fTarget.IsValid())
        return;
    BMessage message(*fSelectionMessage);
    message.AddString("table", Name());
    fTarget.SendMessage(&message);
}


void ShojiTableControl::SetTarget(BHandler* target)
{
    fTarget = BMessenger(target);
}


void ShojiTableControl::SetEditable(bool editable)
{
    if (!editable)
        _EndEdit(false, false);
    fEditable = editable;
    fList->Invalidate();
}


const ShojiTableControl::Cell* ShojiTableControl::CellAt(int32 row, int32 column) const
{
    if (row < 0 || row >= (int32)fRows.size() || column < 0 || column >= (int32)fRows[row].size())
        return NULL;
    return &fRows[row][column];
}


bool ShojiTableControl::FindCell(const std::string& path, int32* row, int32* column) const
{
    for (size_t r = 0; r < fRows.size(); r++) {
        for (size_t c = 0; c < fRows[r].size(); c++) {
            if (!path.empty() && fRows[r][c].path == path) {
                *row = (int32)r;
                *column = (int32)c;
                return true;
            }
        }
    }
    return false;
}


int32 ShojiTableControl::SelectedRow() const
{
    return fList->CurrentSelection();
}


void ShojiTableControl::SelectRow(int32 row)
{
    if (row >= 0 && row < fList->CountItems())
        fList->Select(row);
}


bool ShojiTableControl::_CanChange(int32 row, int32 column) const
{
    const Cell* cell = CellAt(row, column);
    return fEditable && cell != NULL && cell->editable && cell->enabled;
}


bool ShojiTableControl::Activate(int32 row, int32 column, const std::string& value)
{
    if (!_CanChange(row, column))
        return false;
    const Cell& cell = fRows[row][column];
    switch (cell.kind) {
        case kBool:
        {
            const std::string wanted = value.empty() ? (cell.text == "true" ? "false" : "true") : value;
            if (wanted != "true" && wanted != "false")
                return false;
            _Tell(row, column, wanted);
            return true;
        }
        case kChoice:
        {
            const bool known = std::any_of(cell.choices.begin(), cell.choices.end(), [&value](const Choice& c) { return c.value == value; });
            if (!known)
                return false;
            if (value != cell.text)
                _Tell(row, column, value);
            return true;
        }
        default:
            if (value != cell.text)
                _Tell(row, column, value);
            return true;
    }
}


void ShojiTableControl::ChooseFor(int32 row, int32 column)
{
    if (!_CanChange(row, column) || fRows[row][column].kind != kChoice)
        return;
    const Cell cell = fRows[row][column];      // (a copy: the rows can be given again while the menu is open)

    BPopUpMenu menu("table choice", false, false);
    for (const Choice& choice : cell.choices) {
        BMenuItem* item = new BMenuItem(choice.label.c_str(), NULL);
        item->SetMarked(choice.value == cell.text);
        menu.AddItem(item);
    }

    // the cell shows that its menu is open
    const BRect frame = _CellFrame(row, column);
    fOpenRow = row;
    fOpenColumn = column;
    fList->Invalidate(frame);
    if (fList->Window() != NULL)
        fList->Window()->UpdateIfNeeded();

    BMenuItem* picked = menu.Go(fList->ConvertToScreen(BPoint(frame.left, frame.bottom + 1)), false, true);
    fOpenRow = fOpenColumn = -1;
    fList->Invalidate(frame);
    if (picked == NULL)
        return;
    const int32 chosen = menu.IndexOf(picked);
    if (chosen >= 0 && chosen < (int32)cell.choices.size() && cell.choices[chosen].value != cell.text)
        _Tell(row, column, cell.choices[chosen].value);
}


bool ShojiTableControl::BeginEdit(int32 row, int32 column)
{
    if (!_CanChange(row, column) || fRows[row][column].kind != kText)
        return false;
    _EndEdit(true, false);

    const Cell& cell = fRows[row][column];
    fEditSerial++;
    fEditor = new ShojiTableEditor(this, fEditSerial);
    const BRect frame = _CellFrame(row, column);
    font_height height;
    be_plain_font->GetHeight(&height);
    const float top = floorf((frame.Height() - (height.ascent + height.descent)) / 2);
    fEditor->SetInsets(kPadding - 1, top, 3, 0);
    fEditor->MoveTo(frame.LeftTop());
    fEditor->ResizeTo(frame.Width(), frame.Height());
    fEditor->SetText(cell.text.c_str());
    fList->AddChild(fEditor);
    fEditRow = row;
    fEditColumn = column;
    fColumn = column;
    fEditor->SelectAll();
    fEditor->MakeFocus(true);
    return true;
}


bool ShojiTableControl::PendingEdit(std::string* path, std::string* text) const
{
    if (fEditRow < 0 || fEditor == NULL || fEditRow >= (int32)fRows.size() || fEditColumn >= (int32)fRows[fEditRow].size())
        return false;
    const Cell& cell = fRows[fEditRow][fEditColumn];
    if (cell.text == fEditor->Text())
        return false;
    *path = cell.path;
    *text = fEditor->Text();
    return true;
}


void ShojiTableControl::SetEditorText(const char* text)
{
    if (fEditor != NULL)
        fEditor->SetText(text);
}


void ShojiTableControl::EndEdit(bool keep)
{
    _EndEdit(keep, false);
}


void ShojiTableControl::_EndEdit(bool keep, bool refocus)
{
    if (fEditRow < 0)
        return;
    const int32 row = fEditRow;
    const int32 column = fEditColumn;
    fEditRow = fEditColumn = -1;
    fEditSerial++;        // (what the field told while it was taken away is old)

    std::string text;
    if (fEditor != NULL) {
        text = fEditor->Text();
        fList->RemoveChild(fEditor);
        delete fEditor;
        fEditor = NULL;
    }
    if (refocus)
        fList->MakeFocus(true);
    if (keep && row < (int32)fRows.size() && column < (int32)fRows[row].size() && text != fRows[row][column].text)
        _Tell(row, column, text);
}


void ShojiTableControl::SetInvocationMessage(BMessage* message)
{
    delete fInvocationMessage;
    fInvocationMessage = message;
}


bool ShojiTableControl::Invoke(int32 row)
{
    if (fInvocationMessage == NULL || !fEditable)
        return false;
    BMessage message(*fInvocationMessage);
    message.AddString("table", Name());
    message.AddInt32("row", row);
    return fTarget.SendMessage(&message) == B_OK;
}


void ShojiTableControl::_ClickCell(int32 row, int32 column)
{
    fColumn = column;
    fList->InvalidateItem(row);
    const Cell* cell = CellAt(row, column);
    if (cell != NULL && cell->kind == kLink) {
        if (cell->action) {
            if (fEditable && fTarget.IsValid()) {
                BMessage message(fMessage != NULL ? *fMessage : BMessage(kChanged));
                message.AddString("path", cell->path.c_str());
                message.AddBool("action", true);
                fTarget.SendMessage(&message);
            }
        } else if (IsWebAddress(cell->text)) {
            BUrl url(cell->text.c_str(), true);
            url.OpenWithPreferredApplication();
        }
        return;
    }
    if (!_CanChange(row, column))
        return;
    switch (fRows[row][column].kind) {
        case kBool:
            Activate(row, column);
            break;
        case kChoice:
            ChooseFor(row, column);
            break;
        default:
            BeginEdit(row, column);
            break;
    }
}


void ShojiTableControl::_UseCurrentCell()
{
    const int32 row = fList->CurrentSelection();
    if (row >= 0)
        _ClickCell(row, fColumn);
}


void ShojiTableControl::_MoveColumn(int32 by)
{
    const int32 row = fList->CurrentSelection();
    if (row < 0)
        return;
    for (int32 column = fColumn + by; column >= 0 && column < (int32)fColumns.size(); column += by) {
        if (_CanChange(row, column)) {
            fColumn = column;
            fList->InvalidateItem(row);
            return;
        }
    }
}


// the cell that the keys use is one that can be used, else the first that can
void ShojiTableControl::_FixColumn()
{
    const int32 row = fList->CurrentSelection();
    if (row < 0 || row >= (int32)fRows.size())
        return;
    if (_CanChange(row, fColumn))
        return;
    for (int32 column = 0; column < (int32)fRows[row].size(); column++) {
        if (_CanChange(row, column)) {
            fColumn = column;
            return;
        }
    }
}


void ShojiTableControl::_Tell(int32 row, int32 column, const std::string& value)
{
    if (!fTarget.IsValid())
        return;
    BMessage message(fMessage != NULL ? *fMessage : BMessage(kChanged));
    message.AddString("path", fRows[row][column].path.c_str());
    message.AddString("value", value.c_str());
    fTarget.SendMessage(&message);
}


void ShojiTableControl::AttachedToWindow()
{
    BGroupView::AttachedToWindow();
    _UpdateSpinner();
}


// the spinners of the busy cells turn by a timer that is there while a row has one
void ShojiTableControl::_UpdateSpinner()
{
    bool busy = false;
    for (const Row& row : fRows) {
        for (const Cell& cell : row)
            busy = busy || cell.busy;
    }
    if (busy && fSpinTimer == NULL && Window() != NULL) {
        fSpinTimer = new BMessageRunner(BMessenger(this), new BMessage(kMsgSpin), 100000);
    } else if (!busy && fSpinTimer != NULL) {
        delete fSpinTimer;
        fSpinTimer = NULL;
    }
}


void ShojiTableControl::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kMsgAddRow:
            AddRow();
            break;
        case kMsgRemoveRow:
            RemoveRow();
            break;
        case kMsgSpin:
        {
            fSpinStep = (fSpinStep + 1) % 8;
            for (size_t row = 0; row < fRows.size(); row++) {
                for (const Cell& cell : fRows[row]) {
                    if (cell.busy) {
                        fList->InvalidateItem((int32)row);
                        break;
                    }
                }
            }
            break;
        }
        case kEditorDone:
            // (a field that was taken away already is old news)
            if (message->GetInt32("serial", -1) == fEditSerial)
                _EndEdit(message->GetBool("keep", true), message->GetBool("refocus", false));
            break;
        default:
            BGroupView::MessageReceived(message);
            break;
    }
}


bool ShojiTableControl::MoveRow(int32 row, int32 before)
{
    const int32 count = (int32)fRows.size();
    if (!fReorderable || !fEditable || row < 0 || row >= count)
        return false;
    before = std::max<int32>(0, std::min(before, count));
    // (`before` is a place among the rows as they are now: after the row is taken out, the places after it are one less)
    const int32 to = before > row ? before - 1 : before;
    if (to == row)
        return false;

    _EndEdit(false, false);
    Row moved = fRows[row];
    fRows.erase(fRows.begin() + row);
    fRows.insert(fRows.begin() + to, moved);
    fList->MoveItem(row, to);
    fList->Select(to);
    fHeader->Invalidate();
    fList->Invalidate();

    // the target is told, with the message of the table: the owner moves the row in its data and gives the rows again
    if (fTarget.IsValid()) {
        BMessage message(fMessage != NULL ? *fMessage : BMessage(kChanged));
        message.AddString("table", Name());
        message.AddInt32("reorder_from", row);
        message.AddInt32("reorder_to", to);
        fTarget.SendMessage(&message);
    }
    return true;
}


BRect ShojiTableControl::_CellFrame(int32 row, int32 column) const
{
    const BRect item = fList->ItemFrame(row);
    const std::vector<float> edges = ColumnEdges(fList->Bounds().Width() + 1);
    if (column < 0 || column + 1 >= (int32)edges.size())
        return item;
    return BRect(edges[column], item.top, edges[column + 1] - 1, item.bottom);
}


// A column has the width that the user gave it, else what it needs. What is more than the columns need goes to the column that is edited as text (else the first of only text, else the
// last), what is less is taken from it, to half: so a column that is made wider takes it from that one. A column that has a width of the user does not take part.
static float
BaseWidth(const std::vector<float>& measured, const std::vector<float>& user, size_t c)
{
    if (c < user.size() && user[c] > 0)
        return user[c];
    return c < measured.size() ? measured[c] : 0;
}


std::vector<float> ShojiTableControl::ColumnEdges(float width) const
{
    std::vector<float> edges(fColumns.size() + 1, 0);
    float needed = 0;
    for (size_t c = 0; c < fColumns.size(); c++)
        needed += BaseWidth(fWidths, fUserWidths, c);
    const float extra = width - needed;
    const bool flexible = fFlexible >= 0 && (size_t)fFlexible < fUserWidths.size() ? fUserWidths[fFlexible] <= 0 : true;
    // the columns that the table may stretch and cut: not the check boxes, and not those that the user sized
    std::vector<float> widths(fColumns.size(), 0);
    std::vector<bool> free(fColumns.size(), false);
    float freeSum = 0;
    for (size_t c = 0; c < fColumns.size(); c++) {
        widths[c] = BaseWidth(fWidths, fUserWidths, c);
        free[c] = !(c < fCentered.size() && fCentered[c]) && !(c < fUserWidths.size() && fUserWidths[c] > 0);
        if (free[c])
            freeSum += widths[c];
    }
    if (fShared && extra > 0 && freeSum > 0) {
        for (size_t c = 0; c < fColumns.size(); c++) {
            if (free[c])
                widths[c] += floorf(extra * widths[c] / freeSum);
        }
    } else if (!(fShared && extra < 0) && flexible && fFlexible >= 0 && (size_t)fFlexible < widths.size()) {
        float& w = widths[fFlexible];
        w = std::max(w * 0.5f, w + extra);
    }
    // (still too wide: first all of them give what they can spare)
    float total = 0;
    float spare = 0;
    for (size_t c = 0; c < fColumns.size(); c++) {
        total += widths[c];
        if (free[c] && c < fLeast.size())
            spare += std::max(0.0f, widths[c] - fLeast[c]);
    }
    if (total > width + 1 && spare > 0) {
        const float part = std::min(1.0f, (total - width) / spare);
        for (size_t c = 0; c < fColumns.size(); c++) {
            if (free[c] && c < fLeast.size())
                widths[c] -= ceilf(std::max(0.0f, widths[c] - fLeast[c]) * part);
        }
    }
    // (and if that is not enough, all of them give)
    total = 0;
    freeSum = 0;
    for (size_t c = 0; c < fColumns.size(); c++) {
        total += widths[c];
        if (free[c])
            freeSum += widths[c];
    }
    if (total > width + 1 && freeSum > 0) {
        const float over = total - width;
        for (size_t c = 0; c < fColumns.size(); c++) {
            if (free[c])
                widths[c] = std::max(std::min(widths[c], 2 * kPadding + 16), floorf(widths[c] - over * widths[c] / freeSum));
        }
    }
    float x = 0;
    for (size_t c = 0; c < fColumns.size(); c++) {
        edges[c] = x;
        x += widths[c];
    }
    edges[fColumns.size()] = x;
    return edges;
}


int32 ShojiTableControl::DividerAt(float x, float width) const
{
    const std::vector<float> edges = ColumnEdges(width);
    // (between two columns; the end of the last one is the end of the bar)
    for (size_t c = 0; c + 1 < fColumns.size(); c++) {
        if (fabsf(x - edges[c + 1]) <= 3)
            return (int32)c;
    }
    return -1;
}


bool ShojiTableControl::ResizeColumn(int32 column, float width)
{
    if (column < 0 || column >= (int32)fColumns.size())
        return false;
    if (fUserWidths.size() != fColumns.size())
        fUserWidths.assign(fColumns.size(), 0);
    const float available = fList->Bounds().Width() + 1;
    const std::vector<float> edges = ColumnEdges(available);
    // (at least a little, and not more than leaves the columns after it what they need at least: the flexible one half)
    const float smallest = kPadding * 2 + be_plain_font->StringWidth("M") * 2;
    float after = 0;
    for (size_t c = column + 1; c < fColumns.size(); c++) {
        const float base = BaseWidth(fWidths, fUserWidths, c);
        after += (int32)c == fFlexible && fUserWidths[c] <= 0 ? base * 0.5f : base;
    }
    const float largest = std::max(smallest, available - edges[column] - after);
    fUserWidths[column] = floorf(std::max(smallest, std::min(width, largest)));
    fHeader->Invalidate();
    fList->Invalidate();
    return true;
}


bool ShojiTableControl::IsCentered(int32 column) const
{
    return column >= 0 && column < (int32)fCentered.size() && fCentered[column];
}


int32 ShojiTableControl::ColumnAt(float x, float width) const
{
    const std::vector<float> edges = ColumnEdges(width);
    for (size_t c = 0; c < fColumns.size(); c++) {
        if (x >= edges[c] && x < edges[c + 1])
            return (int32)c;
    }
    return -1;
}


void ShojiTableControl::_Measure()
{
    const float em = be_plain_font->StringWidth("M");
    font_height height;
    be_plain_font->GetHeight(&height);

    fWidths.assign(fColumns.size(), 0);
    fLeast.assign(fColumns.size(), 0);
    if (fUserWidths.size() != fColumns.size())
        fUserWidths.assign(fColumns.size(), 0);
    fCentered.assign(fColumns.size(), false);
    fFlexible = -1;
    int32 firstAllText = -1;
    for (size_t c = 0; c < fColumns.size(); c++) {
        float widest = be_plain_font->StringWidth(fColumns[c].c_str()) + kPadding * 2;
        bool allText = true;
        bool allBool = !fRows.empty();
        bool choosing = false;
        for (const Row& row : fRows) {
            if (c >= row.size())
                continue;
            const Cell& cell = row[c];
            if (cell.kind != kBool)
                allBool = false;
            switch (cell.kind) {
                case kBool:
                    allText = false;
                    widest = std::max(widest, ceilf(height.ascent + height.descent) + kPadding * 2);
                    break;
                case kChoice:
                {
                    allText = false;
                    choosing = true;
                    float choices = be_plain_font->StringWidth(cell.text.c_str());
                    for (const Choice& choice : cell.choices)
                        choices = std::max(choices, be_plain_font->StringWidth(choice.label.c_str()));
                    // (room around the longest choice, so that the menus are easy to read)
                    widest = std::max(widest, choices + 24 + kPadding * 2 + em * 2);
                    break;
                }
                case kLink:
                    // (a link shows the host, not the whole address)
                    allText = false;
                    widest = std::max(widest, std::min(be_plain_font->StringWidth((cell.action ? cell.text : LinkLabel(cell.text)).c_str()), em * 30) + kPadding * 2 + 2);
                    break;
                default:
                    widest = std::max(widest, std::min(be_plain_font->StringWidth(cell.text.c_str()), em * 30) + kPadding * 2 + 2
                        + (cell.state.empty() ? 0 : ceilf(height.ascent + height.descent) + 6));
                    if (cell.editable) {
                        widest = std::max(widest, em * 12 + kPadding * 2);
                        if (fFlexible < 0)
                            fFlexible = (int32)c;
                    }
                    break;
            }
        }
        if (allText && firstAllText < 0)
            firstAllText = (int32)c;
        fCentered[c] = allBool;
        fWidths[c] = ceilf(widest);
        fLeast[c] = ceilf(choosing ? widest - em : allBool ? widest : widest * 0.75f);
    }
    fShared = fFlexible < 0;
    if (fFlexible < 0)
        fFlexible = firstAllText >= 0 ? firstAllText : (int32)fColumns.size() - 1;
}
