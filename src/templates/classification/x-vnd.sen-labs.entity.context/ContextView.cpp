/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ContextView.h"

#include <Catalog.h>
#include <CheckBox.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <TextControl.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ContextView"


static const char* kTimeHelp = "Enter a date and time (2026-11-14 10:00) or a date for the whole day.";


// (an empty place that the window fills: the rows of a context that are no attributes of its folder, see ShojiContext.h)
static BView* Rows(const char* name)
{
    BGroupView* rows = new BGroupView(name, B_VERTICAL, B_USE_HALF_ITEM_SPACING);
    rows->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    return rows;
}


// (what the context is linked to, in a field whose list the window fills, and beside it whether the context switches on by it)
static BView* Linked(const char* name, const char* option, const char* label)
{
    BGroupView* row = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
    row->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    row->GroupLayout()->SetInsets(0);
    row->AddChild(new BTextControl(name, NULL, "", NULL));
    row->AddChild(new BCheckBox(option, label, NULL));
    return row;
}


ContextView::ContextView() : FormView("Context View") {
    AddView(B_TRANSLATE("Name"), Rows("shoji:contextName"));
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("dcterms:accessRights", B_TRANSLATE("Access"));
    AddControls("shoji:contextPlace", B_TRANSLATE("Place"), Linked("shoji:contextPlace", "SEN:activateNearby", B_TRANSLATE("Activate when nearby")));
    AddField("schema:startDate", B_TRANSLATE("From"))->SetToolTip(B_TRANSLATE(kTimeHelp));
    AddField("schema:endDate", B_TRANSLATE("To"))->SetToolTip(B_TRANSLATE(kTimeHelp));
    AddControls("shoji:contextEvent", B_TRANSLATE("Event"), Linked("shoji:contextEvent", "SEN:activateOnTime", B_TRANSLATE("Activate on time")));
    // what it will do by itself, or why it can't
    AddView("", Rows("shoji:contextStatus"));
    Finish();
}

ContextView::~ContextView()
{
}
