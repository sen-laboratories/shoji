/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

/** What a template can ask of the window, in the archive of the template beside the views. */

// bool: the file is a text (a Markdown note): an editor for it is below the form, and it takes the room that the window has
#define SHOJI_FIELD_TEXT "shoji:text"
// messages, optional, any number: each is sent when an attribute was stored (bound to the control of the attribute by the template). Besides what it says to the receiver it has the two
// strings below; the window adds the file as `refs`.
#define SHOJI_FIELD_ON_COMMIT "shoji:onCommit"
#define SHOJI_FIELD_ON_COMMIT_ATTR "shoji:attribute"
#define SHOJI_FIELD_ON_COMMIT_TARGET "shoji:target"
// string: the signature of the plugin of a note (the journal): it applies templates, says what follows a change of the date or the kind (sensei::cmd::kNoteTemplate, kNoteMoved) and
// has the settings that the button Settings shows
#define SHOJI_FIELD_NOTE_HELPER "shoji:noteHelper"
// strings, any number: attributes whose date control has a calendar beside it
#define SHOJI_FIELD_PICK_DAY "shoji:pickDay"
// strings: the row of the first attribute is moved to the end of the row of the second (a short field beside a date)
#define SHOJI_FIELD_ROW_MOVE "shoji:rowMove"
#define SHOJI_FIELD_ROW_WITH "shoji:rowWith"
