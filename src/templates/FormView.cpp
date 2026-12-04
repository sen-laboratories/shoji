/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include <Button.h>
#include <math.h>
#include <ControlLook.h>
#include <Font.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <StringView.h>
#include <TextControl.h>

#include "FormView.h"
#include "../app/ShojiAttributes.h"

FormView::FormView(const char* name) : BGridView(be_control_look->DefaultItemSpacing(), be_control_look->DefaultLabelSpacing()), fRows(0)
{
    SetName(name);
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetFont(be_plain_font);
    GridLayout()->SetInsets(0, 0, 0, 0);
}

FormView::FormView(BMessage* archive) : BGridView(archive), fRows(0)
{
}

BArchivable* FormView::Instantiate(BMessage* archive)
{
    if (!validate_instantiation(archive, "FormView"))
        return NULL;
    return new FormView(archive);
}

FormView::~FormView()
{
}

BTextControl* FormView::AddField(const char* attribute, const char* label)
{
    // the label is a view of its own in the first column (a text control has no say in how wide its label is when it stands in a layout), the field has none
    // (the label is named after the attribute too, so that its help can be found: <attribute>:label)
    BString labelName(attribute);
    labelName << ":label";
    BStringView* labelView = new BStringView(labelName.String(), label);
    labelView->SetAlignment(B_ALIGN_RIGHT);
    labelView->SetExplicitAlignment(BAlignment(B_ALIGN_RIGHT, B_ALIGN_VERTICAL_CENTER));
    BTextControl* field = new BTextControl(attribute, NULL, "", NULL);

    GridLayout()->AddView(labelView, 0, fRows);
    GridLayout()->AddView(field, 1, fRows);
    fRows++;
    return field;
}

void FormView::AddView(const char* label, BView* view)
{
    BStringView* labelView = new BStringView(NULL, label);
    labelView->SetAlignment(B_ALIGN_RIGHT);
    // (a row that is several lines high: the label is beside the first)
    labelView->SetExplicitAlignment(BAlignment(B_ALIGN_RIGHT, B_ALIGN_TOP));
    GridLayout()->AddView(labelView, 0, fRows);
    GridLayout()->AddView(view, 1, fRows);
    fRows++;
}

void FormView::Finish()
{
    GridLayout()->SetColumnWeight(0, 0);
    GridLayout()->SetColumnWeight(1, 1);
}
