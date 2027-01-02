/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Entry.h>
#include <Handler.h>
#include <MessageRunner.h>
#include <String.h>
#include <View.h>

#include <vector>

class BTextControl;
class BStringView;
class ShojiLinkLabel;
namespace sen { class FilterPopUpMenu; }

/**
 * The rows of the form of a context that are no attributes of its folder: its name (the name of the folder), the place that it is located near and the event that it is
 * active during (relations, asked of and told to the SEN server), each chosen in a field with the list of all of them, and what the server says it will do by itself.
 *
 * The template of a context (ContextView) has the views at these places; this fills them.
 */
namespace shoji {

/** posted to the window: the folder was renamed ("refs"), and when rows were added or taken away */
constexpr uint32 kMsgContextRenamed = 'SHxr';
constexpr uint32 kMsgContextResized = 'SHxs';
/** sent to the binding: show the folder of the context (the name under its picture is a link) */
constexpr uint32 kMsgContextFolder = 'SHxf';

class ContextBinding : public BHandler {
public:
						ContextBinding(const entry_ref& folder, BView* form);
	virtual				~ContextBinding();

	/** Call when the handler is part of the window: fills the rows. */
	void				Build();
	/** Call when the views are in the window: the fields get their lists. */
	void				Attach();
	/** The window is the active one again: places and events may have been made or renamed meanwhile. */
	void				Reload();
	/** What was typed into a field and not entered yet: a name that is one of the list, or nothing, is taken. */
	void				Commit();
	/** The label @p name was clicked: opens what its field shows. False if the label is none of this. */
	bool				OpenLinked(const char* name);

	virtual	void		MessageReceived(BMessage* message);

private:
	struct Choice {
		BString			label;
		entry_ref		ref;
	};

	struct Linked {
		const char*		name = NULL;		///< of the field, and of its label + ":label"
		const char*		relation = NULL;
		const char*		type = NULL;		///< the type of the entities
		const char*		newName = NULL;
		BTextControl*	field = NULL;
		sen::FilterPopUpMenu*	menu = NULL;
		ShojiLinkLabel*	link = NULL;		///< the label of the field
		std::vector<Choice>	choices;		///< what the list offers
		bool			linked = false;		///< whether the field shows a target
		entry_ref		target;
		BString			label;				///< what the field shows
		BString			id;					///< of the target
		entry_ref		preferred;			///< the one to show when there are several (the one chosen here)
	};

	void				_LinkLabel(Linked& links);
	void				_FillLinks(Linked& links);
	void				_Take(Linked& links, const char* text);
	void				_Set(Linked& links, const entry_ref& target);
	void				_Remove(Linked& links, const char* id);
	void				_New(Linked& links, const char* title);
	void				_Open(const entry_ref& ref);
	void				_Rename();
	void				_UpdateStatus();

	entry_ref			fFolder;
	BView*				fForm;
	bool				fDefault;
	Linked				fLinks[2];
	BTextControl*		fName = NULL;
	std::vector<BStringView*>	fStatus;
	BMessageRunner*		fRefresh = NULL;
};

}	// namespace shoji
