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
#include "ShojiTemplateOptions.h"

FormView::FormView(const char* name) : BGridView(be_control_look->DefaultItemSpacing(), be_control_look->DefaultLabelSpacing()), fRows(0), fEditText(false)
{
    SetName(name);
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetFont(be_plain_font);
    GridLayout()->SetInsets(0, 0, 0, 0);
}

FormView::FormView(BMessage* archive) : BGridView(archive), fRows(0), fEditText(false)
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

void FormView::AddControls(const char* name, const char* label, BView* view)
{
    BString labelName(name);
    labelName << ":label";
    BStringView* labelView = new BStringView(labelName.String(), label);
    labelView->SetAlignment(B_ALIGN_RIGHT);
    labelView->SetExplicitAlignment(BAlignment(B_ALIGN_RIGHT, B_ALIGN_VERTICAL_CENTER));
    GridLayout()->AddView(labelView, 0, fRows);
    GridLayout()->AddView(view, 1, fRows);
    fRows++;
}

void FormView::Finish()
{
    GridLayout()->SetColumnWeight(0, 0);
    GridLayout()->SetColumnWeight(1, 1);
}

void FormView::BindMessage(const char* attribute, const BMessage& message, const char* target)
{
    BMessage bound(message);
    bound.AddString(SHOJI_FIELD_ON_COMMIT_ATTR, attribute);
    bound.AddString(SHOJI_FIELD_ON_COMMIT_TARGET, target);
    fBindings.AddMessage(SHOJI_FIELD_ON_COMMIT, &bound);
}

status_t FormView::Archive(BMessage* into, bool deep) const
{
    status_t status = BGridView::Archive(into, deep);
    if (status == B_OK && fEditText)
        status = into->AddBool(SHOJI_FIELD_TEXT, true);
    char* name;
    type_code type;
    int32 count;
    for (int32 i = 0; status == B_OK && fOptions.GetInfo(B_STRING_TYPE, i, &name, &type, &count) == B_OK; i++) {
        for (int32 j = 0; status == B_OK && j < count; j++)
            status = into->AddString(name, fOptions.GetString(name, j, ""));
    }
    BMessage bound;
    for (int32 i = 0; status == B_OK && fBindings.FindMessage(SHOJI_FIELD_ON_COMMIT, i, &bound) == B_OK; i++)
        status = into->AddMessage(SHOJI_FIELD_ON_COMMIT, &bound);
    return status;
}
