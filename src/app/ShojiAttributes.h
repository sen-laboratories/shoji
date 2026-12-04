/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */
#pragma once

#include <Control.h>
#include <Message.h>
#include <Node.h>
#include <String.h>
#include <TypeConstants.h>
#include <View.h>

#include <vector>

#include <sen/SenAttrInfo.h>
#include <sen/SenAttrValues.h>

// sent by a control to its window: the value was changed but is not stored yet
#define SHOJI_MSG_ATTR_EDITED   'SHed'
// sent by a control to its window: store the value (Enter, click on a check box)
#define SHOJI_MSG_ATTR_COMMIT   'SHco'
// string field of both messages: the name of the attribute
#define SHOJI_FIELD_ATTR        "shoji:attr"
// sent by the list of common values that follows a text field (sen::FilterPopUpMenu): a value was picked; it is in the field already and is stored
#define SHOJI_MSG_CHOSEN        'SHcn'
// the last item of the list of Repeats (`Custom...`): the window for a repeat cycle is opened (sen::RepeatPickerWindow), which writes the words and the rule itself
#define SHOJI_MSG_REPEAT_PICKER 'SHrp'
// sent by that window after it wrote the attributes: the field shows them
#define SHOJI_MSG_REPEAT_DONE   'SHrd'

/*
 * One attribute of the MIME type of the edited file, as declared in its attribute info
 * ("attr:name", "attr:public_name", "attr:type", "attr:viewable", "attr:editable").
 */
struct ShojiAttribute {
    BString     name;
    BString     label;
    type_code   type;
    bool        viewable;   // declared viewable: shown by the generated form (a template shows the fields it names, whatever the type says)
    bool        editable;   // declared editable, and the file can be written
    sen::ListConfig list;   // the value is a list in one string: shown as a list of values
    BString     description;    // what the attribute is, for the user (SEN:description of the attribute info): the help of its field
};

typedef std::vector<ShojiAttribute> ShojiAttributeList;

// The raw value of an attribute (type and bytes), to put it back exactly as it was, whatever its type.
struct ShojiAttributeSnapshot {
    ShojiAttributeSnapshot() : present(false), type(0) {}

    bool                present;    // false: the file did not have the attribute
    type_code           type;
    std::vector<uint8>  data;
};

namespace shoji {

// types that can be shown and stored: strings, booleans, integers, floating point numbers and time
bool        IsSupportedType(type_code type);

// appends the attributes of a MIME type attribute info that are not in the list yet (all of them: "viewable" is for the columns of lists, and decides what the
// generated form shows; a template names its fields itself, and the biography of a person is not viewable but is in the form).
void        AttributesFromMimeInfo(const BMessage& attrInfo, ShojiAttributeList* attrs);

// For a type that declares nothing to show: the attributes that the file has itself, those that Shoji can show and edit (not the ones of the system,
// of the file manager and of SEN: BEOS:, SYS:, _trk/, SEN:), added after those that are there already.
void        AttributesOfFile(BNode& node, ShojiAttributeList* attrs);

// reads an attribute of the file as text. The type of the attribute is set to the type found in
// the file, so that storing never changes it. B_ENTRY_NOT_FOUND: the file does not have it.
status_t    LoadAttribute(BNode& node, ShojiAttribute* attr, BString* text);

// stores text as value of the attribute, converted to its type. An empty value removes the attribute.
// B_BAD_VALUE: the text is not a valid value of the type, B_NOT_SUPPORTED: the type is not supported.
status_t    StoreAttribute(BNode& node, const ShojiAttribute& attr, const char* text);

// B_NOT_SUPPORTED: too large to be kept
status_t    SnapshotAttribute(BNode& node, const char* name, ShojiAttributeSnapshot* snapshot);
bool        SnapshotMatches(BNode& node, const char* name, const ShojiAttributeSnapshot& snapshot);
status_t    RestoreAttribute(BNode& node, const char* name, const ShojiAttributeSnapshot& snapshot);

// the value of a control as text (check boxes: "1" or "0"), false if the control is not supported.
bool        GetControlValue(BView* view, BString* text);
bool        SetControlValue(BView* view, const char* text);

// A text field whose common values stand for something else that is stored (sento SenAttrValues.h: the service of an account is shown as Bluesky, stored as https://bsky.app):
// SetControlValue() shows the value, GetControlValue() gives what is stored. Forget it before the field goes.
void        SetStoredForms(BView* view, const sen::attrvalues::Values& values);
void        ForgetStoredForms(BView* view);

// A control that shows a value that cannot be changed. A text field is not disabled (that would grey its label, too, and a label is always readable): it cannot be edited and
// has the look of a disabled field. The other controls are disabled.
void        SetControlEditable(BControl* control, bool editable);

// The help of a field (what its attribute is): the tooltip of the view and of the views it is made of (the text view of a text control, the list of a list control).
// A part that has a tooltip of its own (how the values of a list are edited) keeps it, below the help.
void        SetFieldHelp(BView* view, const char* help);

}   // namespace shoji
