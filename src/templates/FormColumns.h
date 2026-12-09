/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <GridView.h>

class BGridView;
class BGroupView;
class BTextControl;

/**
 * A form of two columns: the fields on the left (labels and fields, as in a FormView), the lists on the right, one below the other with the label above each (the accounts, the
 * groups, the other pages of a person). The columns are equally wide; the column of lists is as high as the fields, and its lists share that height by the number of their
 * values (equally while they are empty).
 *
 * A template is restored from its archive as views of Haiku (the root is a plain view with the grid layout): what has to be done when the form is shown is done by
 * the static functions, which find the column by its name. The columns are views of Haiku themselves (a grid view, group views), not classes of Shoji: the card of the
 * graph of SEN (sento SenEntityCard.h) restores the template in another program, where a class of Shoji cannot be made.
 */
class FormColumns : public BGridView {
    public:
                        FormColumns(const char* name);
                        FormColumns(BMessage* archive);
        virtual        ~FormColumns();

        static BArchivable* Instantiate(BMessage* archive);

        /** a field of the left column (as FormView::AddField: the label on the left, right-aligned, named <attribute>:label, the field named after the attribute) */
        BTextControl*   AddField(const char* attribute, const char* label);

        /** a list in the right column, with its label above it: a text field named after the attribute, which Shoji replaces with the control for lists */
        BTextControl*   AddList(const char* attribute, const char* label);

        /** the least width of the text fields of the left column (the column of lists is as wide, see Balance()); without it they get what the window leaves them */
        void            SetMinFieldWidth(float width);

        /** the name of the column of lists */
        static const char* const kListColumn;

        /** both columns as wide as the wider one needs, the fields at the top of theirs; at run time, after the lists are in place and again once the form is in its window, where the fields get their final width. In a form of one or two columns, a control that does not stretch (a date) no longer keeps the other fields from growing with the window */
        static void     Balance(BView* root);
        /** whether a view is in the column of lists */
        static bool     InListColumn(BView* view);
        /** the share of the height of the column that the list (or its section) asks for */
        static void     SetListWeight(BView* list, float weight);

    private:
        BGridView*      fFields;
        int32           fRows;
        BGroupView*     fLists;
};
