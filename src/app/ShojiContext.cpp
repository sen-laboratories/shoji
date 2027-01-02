/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiContext.h"

#include <Alert.h>
#include <Application.h>
#include <Control.h>
#include <Catalog.h>
#include <CheckBox.h>
#include <Collator.h>
#include <Directory.h>
#include <File.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <Locale.h>
#include <Messenger.h>
#include <Node.h>
#include <NodeInfo.h>
#include <Path.h>
#include <Query.h>
#include <StringView.h>
#include <TextControl.h>
#include <Volume.h>
#include <VolumeRoster.h>
#include <Window.h>
#include <fs_attr.h>

#include <algorithm>
#include <set>
#include <string>

#include <sen/Sen.h>
#include <sen/SenFilterMenu.h>
#include <sen/SenLibrary.h>
#include <sen/SenOntoCore.h>
#include <sen/SenOntoSpatial.h>
#include <sen/SenOntoTemporal.h>
#include <sen/SenTrash.h>

#include "ShojiLinkLabel.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiContext"

namespace shoji {

namespace {

constexpr uint32 kMsgField = 'SXfl';
constexpr uint32 kMsgPicked = 'SXpk';
constexpr uint32 kMsgNew = 'SXnw';
constexpr uint32 kMsgRename = 'SXrn';
constexpr uint32 kMsgRefresh = 'SXrf';

constexpr char kFileManager[] = "application/x-vnd.Be-TRAK";
constexpr bigtime_t kTimeout = 5000000;


struct Found {
	entry_ref	ref;
	BString		label;
	long long	when = 0;
};


/** the title of a file, else its name */
BString
TitleOf(const entry_ref& ref)
{
	BNode node(&ref);
	BString title;
	if (node.InitCheck() != B_OK || node.ReadAttrString("dc:title", &title) != B_OK || title.IsEmpty())
		title = ref.name;
	return title;
}


/** all files of a type on all volumes, the newest first (events: by their start) */
std::vector<Found>
FilesOfType(const char* type)
{
	std::vector<Found> found;
	BVolumeRoster roster;
	BVolume volume;
	while (roster.GetNextVolume(&volume) == B_OK) {
		if (!volume.KnowsQuery())
			continue;
		BQuery query;
		query.SetVolume(&volume);
		query.PushAttr("BEOS:TYPE");
		query.PushString(type);
		query.PushOp(B_EQ);
		if (query.Fetch() != B_OK)
			continue;
		entry_ref ref;
		while (query.GetNextRef(&ref) == B_OK) {
			BEntry entry(&ref);
			// (the templates of the New menu are not offered)
			BPath path;
			if (!entry.Exists() || sen::trash::IsInTrash(ref) || entry.GetPath(&path) != B_OK || strstr(path.Path(), "/Tracker New Templates/") != NULL)
				continue;
			Found each;
			each.ref = ref;
			each.label = TitleOf(ref);
			BNode node(&ref);
			int64 start = 0;
			if (node.ReadAttr(sen::onto::temporal::attr::kStartDate, B_TIME_TYPE, 0, &start, sizeof(start)) == sizeof(start) && start != 0) {
				each.when = start;
				char date[32];
				const time_t moment = static_cast<time_t>(start);
				struct tm parts;
				if (localtime_r(&moment, &parts) != NULL && strftime(date, sizeof(date), "%Y-%m-%d", &parts) > 0)
					each.label << " (" << date << ")";
			} else
				node.GetModificationTime(reinterpret_cast<time_t*>(&each.when));
			found.push_back(each);
		}
	}
	// (events by their start, the newest first; everything else by name)
	BCollator collator;
	BLocale::Default()->GetCollator(&collator);
	const bool byTime = strcmp(type, sen::onto::temporal::mime::kEvent) == 0;
	std::sort(found.begin(), found.end(), [&](const Found& one, const Found& other) {
		return byTime ? one.when > other.when : collator.Compare(one.label.String(), other.label.String()) < 0;
	});
	return found;
}


/** the row of a view in a grid, by its first column; -1 if it is not there */
int32
RowOf(BGridLayout* grid, BView* view)
{
	// (an item that spans cells is answered with something that is no item: only what the layout has is looked at)
	std::set<BLayoutItem*> items;
	for (int32 i = 0; i < grid->CountItems(); i++)
		items.insert(grid->BLayout::ItemAt(i));
	for (int32 row = 0; row < grid->CountRows(); row++) {
		BLayoutItem* item = grid->ItemAt(0, row);
		if (items.count(item) != 0 && item->View() == view)
			return row;
	}
	return -1;
}

}	// namespace


ContextBinding::ContextBinding(const entry_ref& folder, BView* form)
	:
	BHandler("context"),
	fFolder(folder),
	fForm(form),
	fDefault(strcmp(folder.name, sen::config::kContextDefault) == 0)
{
	fLinks[0].name = "shoji:contextPlace";
	fLinks[0].relation = sen::onto::spatial::mime::kLocatedNear;
	fLinks[0].type = sen::onto::spatial::mime::kPlace;
	fLinks[0].newName = "New Place";
	fLinks[1].name = "shoji:contextEvent";
	fLinks[1].relation = sen::onto::temporal::mime::kTemporalActiveDuring;
	fLinks[1].type = sen::onto::temporal::mime::kEvent;
	fLinks[1].newName = "New Event";
}


ContextBinding::~ContextBinding()
{
	// (the lists follow text views of the window: they end while those are there)
	for (Linked& links : fLinks)
		delete links.menu;
	delete fRefresh;
}


void
ContextBinding::Build()
{
	if (BView* group = fForm->FindView("shoji:contextName")) {
		fName = new BTextControl("name", NULL, fFolder.name, new BMessage(kMsgRename));
		fName->SetTarget(this);
		// (the default context is what there always is: it keeps its name)
		fName->SetEnabled(!fDefault);
		group->AddChild(fName);
	}
	for (Linked& links : fLinks) {
		links.field = dynamic_cast<BTextControl*>(fForm->FindView(links.name));
		if (links.field == NULL)
			continue;
		links.field->SetMessage(new BMessage(kMsgField));
		links.field->Message()->AddInt32("which", &links == &fLinks[1] ? 1 : 0);
		links.field->SetTarget(this);
		links.field->SetEnabled(!fDefault);
		// (room for the name of an event with its day, beside the option)
		links.field->SetExplicitMinSize(BSize(be_plain_font->StringWidth("Annual Meeting of All (2027-01-01)"), B_SIZE_UNSET));
		_LinkLabel(links);
		_FillLinks(links);
	}
	// (the two options are as wide as each other: the fields beside them end at one place)
	BControl* options[2] = {dynamic_cast<BControl*>(fForm->FindView(sen::onto::core::attr::kActivateNearby)),
		dynamic_cast<BControl*>(fForm->FindView(sen::onto::core::attr::kActivateOnTime))};
	float width = 0;
	for (BControl* option : options) {
		if (option != NULL)
			width = std::max(width, option->PreferredSize().width);
	}
	for (BControl* option : options) {
		if (option != NULL) {
			option->SetExplicitMinSize(BSize(width, B_SIZE_UNSET));
			option->SetExplicitMaxSize(BSize(width, B_SIZE_UNSET));
		}
	}
	// (the default context is never private either)
	if (fDefault) {
		for (const char* name : {sen::access::kAttribute, sen::onto::core::attr::kActivateNearby, sen::onto::core::attr::kActivateOnTime}) {
			if (BControl* control = dynamic_cast<BControl*>(fForm->FindView(name)))
				control->SetEnabled(false);
		}
	}
	_UpdateStatus();
	// (controls get their height when they are in the window: it is sized again then)
	Looper()->PostMessage(kMsgContextResized);
	// (where we are becomes known a while after it was asked for, and time passes)
	fRefresh = new BMessageRunner(BMessenger(this), BMessage(kMsgRefresh), 3000000);
}


/** The label of a field is a link to what the field shows. */
void
ContextBinding::_LinkLabel(Linked& links)
{
	BString name(links.name);
	name << ":label";
	BStringView* label = dynamic_cast<BStringView*>(fForm->FindView(name.String()));
	BGridLayout* grid = label != NULL ? dynamic_cast<BGridLayout*>(label->Parent()->GetLayout()) : NULL;
	const int32 row = grid != NULL ? RowOf(grid, label) : -1;
	if (row < 0)
		return;
	ShojiLinkLabel* link = new ShojiLinkLabel(links.name, label->Text());
	if (!grid->RemoveView(label)) {
		delete link;
		return;
	}
	grid->AddView(link, 0, row);
	delete label;
	links.link = link;
}


void
ContextBinding::Attach()
{
	for (Linked& links : fLinks) {
		if (links.field == NULL || links.menu != NULL || fDefault)
			continue;
		const int32 which = &links == &fLinks[1] ? 1 : 0;
		BMessage* picked = new BMessage(kMsgPicked);
		picked->AddInt32("which", which);
		links.menu = new sen::FilterPopUpMenu(links.name, picked);
		std::vector<std::string> texts;
		for (const Choice& choice : links.choices)
			texts.push_back(choice.label.String());
		links.menu->SetValues(texts);
		links.menu->SetTargetForChoice(this);
		BMessage make(kMsgNew);
		make.AddInt32("which", which);
		links.menu->SetCreateItem(which == 0 ? B_TRANSLATE("New place") : B_TRANSLATE("New event"),
			B_TRANSLATE("Create ‘%text%’" B_UTF8_ELLIPSIS), BMessenger(this), make);
		links.menu->AttachTo(links.field->TextView());
	}
}


void
ContextBinding::Reload()
{
	for (Linked& links : fLinks) {
		// (a field that is being typed into is left alone, and so is its list)
		if (links.field != NULL && !links.field->TextView()->IsFocus())
			_FillLinks(links);
	}
	_UpdateStatus();
}


void
ContextBinding::Commit()
{
	for (Linked& links : fLinks) {
		if (links.field == NULL || fDefault)
			continue;
		BString text(links.field->Text());
		text.Trim();
		if (text.IsEmpty() && links.linked)
			_Remove(links, BString(links.id).String());
		for (const Choice& choice : links.choices) {
			if (choice.label.ICompare(text) == 0 && (!links.linked || text.ICompare(links.label) != 0)) {
				_Set(links, entry_ref(choice.ref));
				break;
			}
		}
	}
}


bool
ContextBinding::OpenLinked(const char* name)
{
	for (const Linked& links : fLinks) {
		if (strcmp(name, links.name) == 0) {
			if (links.linked)
				_Open(links.target);
			return true;
		}
	}
	return false;
}


void
ContextBinding::MessageReceived(BMessage* message)
{
	Linked& links = fLinks[message->GetInt32("which", 0) == 1 ? 1 : 0];
	switch (message->what) {
		case kMsgField:
			if (links.field != NULL)
				_Take(links, links.field->Text());
			break;
		case kMsgPicked:
			_Take(links, message->GetString("value", ""));
			break;
		case kMsgNew:
			_New(links, message->GetString("text", ""));
			break;
		case kMsgRename:
			_Rename();
			break;
		case kMsgContextFolder:
		{
			BMessage open(B_REFS_RECEIVED);
			open.AddRef("refs", &fFolder);
			open.AddBool(sen::key::kOpenAsFolder, true);
			BMessenger(kFileManager).SendMessage(&open);
			break;
		}
		case kMsgRefresh:
			_UpdateStatus();
			break;
		default:
			BHandler::MessageReceived(message);
	}
}


/** What the context is linked to now, as the server has it, and what can be chosen. */
void
ContextBinding::_FillLinks(Linked& links)
{
	links.choices.clear();
	std::set<std::string> labels;
	for (const Found& found : FilesOfType(links.type)) {
		Choice choice;
		choice.label = found.label;
		choice.ref = found.ref;
		// (the field and the list tell them apart by their text)
		for (int32 i = 2; labels.count(choice.label.String()) != 0; i++) {
			choice.label = found.label;
			choice.label << " [" << i << "]";
		}
		labels.insert(choice.label.String());
		links.choices.push_back(choice);
	}

	BMessage ask(sen::cmd::kRelationsGet);
	ask.AddRef(sen::key::kSourceRef, &fFolder);
	ask.AddString(sen::key::kRelationType, links.relation);
	ask.AddBool(sen::key::kIdToRefMap, true);
	// (this is where the person sets the context up: what is private is shown)
	ask.AddBool(sen::key::kWithPrivate, true);
	BMessage reply, targets, names;
	if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, kTimeout, kTimeout) == B_OK) {
		reply.FindMessage(sen::key::kIdToRefMap, &targets);
		reply.FindMessage(sen::key::kIdToNameMap, &names);
	}
	links.linked = false;
	links.label = "";
	links.id = "";
	std::vector<std::pair<entry_ref, BString> > all;	// (label)
	char* id;
	type_code type;
	for (int32 i = 0; targets.GetInfo(B_REF_TYPE, i, &id, &type) == B_OK; i++) {
		entry_ref ref;
		if (targets.FindRef(id, &ref) != B_OK)
			continue;
		BString label(names.GetString(id, ref.name));
		for (const Choice& choice : links.choices) {
			if (choice.ref == ref)
				label = choice.label;
		}
		all.push_back({ref, label});
		if (!links.linked || ref == links.preferred) {
			links.linked = true;
			links.target = ref;
			links.label = label;
			links.id = id;
		}
	}
	links.field->SetText(links.label.String());
	if (links.link != NULL)
		links.link->SetFollowable(links.linked);
	// (a context can be linked to several, made elsewhere: the field shows one, the tool tip the others)
	BString others;
	for (const auto& each : all) {
		if (!(each.first == links.target))
			others << (others.IsEmpty() ? "" : ", ") << each.second;
	}
	BString tip(links.label);
	if (!others.IsEmpty())
		tip << "\n" << B_TRANSLATE("Also linked:") << " " << others;
	links.field->SetToolTip(tip.IsEmpty() ? NULL : tip.String());
	if (links.menu != NULL) {
		std::vector<std::string> texts;
		for (const Choice& choice : links.choices)
			texts.push_back(choice.label.String());
		links.menu->SetValues(texts);
	}
}


/** What the field says was entered: one of the list is linked, nothing unlinks, anything else is taken back. */
void
ContextBinding::_Take(Linked& links, const char* entered)
{
	BString text(entered);
	text.Trim();
	if (text == links.label)
		return;
	if (text.IsEmpty()) {
		if (links.linked)
			_Remove(links, BString(links.id).String());
		return;
	}
	for (const Choice& choice : links.choices) {
		if (choice.label.ICompare(text) == 0) {
			_Set(links, entry_ref(choice.ref));
			return;
		}
	}
	links.field->SetText(links.label.String());
}


/** Links the context to @p target instead of what the field showed. */
void
ContextBinding::_Set(Linked& links, const entry_ref& target)
{
	if (links.linked && links.target == target) {
		links.field->SetText(links.label.String());
		return;
	}
	const BString before(links.linked ? links.id : BString());
	BMessage add(sen::cmd::kRelationAdd);
	add.AddRef(sen::key::kSourceRef, &fFolder);
	add.AddString(sen::key::kRelationType, links.relation);
	add.AddRef(sen::key::kTargetRef, &target);
	BMessage reply;
	status_t result = BMessenger(sen::kServerSignature).SendMessage(&add, &reply, kTimeout, kTimeout);
	if (result == B_OK)
		result = reply.GetInt32(sen::key::kResult, B_OK);
	if (result != B_OK) {
		BString text(B_TRANSLATE("It couldn't be linked to the context."));
		text << "\n" << strerror(result);
		(new BAlert("context", text.String(), B_TRANSLATE("OK")))->Go(NULL);
		_FillLinks(links);
		return;
	}
	links.preferred = target;
	if (!before.IsEmpty())
		_Remove(links, before.String());
	else {
		_FillLinks(links);
		_UpdateStatus();
	}
}


void
ContextBinding::_Remove(Linked& links, const char* id)
{
	BMessage remove(sen::cmd::kRelationRemove);
	remove.AddRef(sen::key::kSourceRef, &fFolder);
	remove.AddString(sen::key::kRelationType, links.relation);
	remove.AddString(sen::key::kTargetId, id);
	BMessage reply;
	BMessenger(sen::kServerSignature).SendMessage(&remove, &reply, kTimeout, kTimeout);
	_FillLinks(links);
	_UpdateStatus();
}


/** A new place or event in the Library, linked and opened, so that its address or times can be filled in; `title` is what was typed, if anything was. */
void
ContextBinding::_New(Linked& links, const char* title)
{
	entry_ref folder;
	status_t result = sen::library::FolderFor(links.type, &folder);
	BDirectory directory(&folder);
	if (result == B_OK)
		result = directory.InitCheck();
	entry_ref made;
	if (result == B_OK) {
		// (what was typed names it; a slash cannot be in the name of a file, and that has a length)
		BString base(*title != '\0' ? title : links.newName);
		base.ReplaceAll("/", "-");
		while (base.Length() > B_FILE_NAME_LENGTH - 8)
			base.TruncateChars(base.CountChars() - 1);
		BString name(base);
		for (int32 i = 2; directory.Contains(name.String()); i++) {
			name = base;
			name << " " << i;
		}
		BFile file;
		result = directory.CreateFile(name.String(), &file, true);
		if (result == B_OK)
			result = BNodeInfo(&file).SetType(links.type);
		if (result == B_OK && *title != '\0') {
			BString typed(title);
			file.WriteAttrString(sen::onto::spatial::attr::kTitle, &typed);
		}
		if (result == B_OK)
			result = BEntry(&directory, name.String()).GetRef(&made);
	}
	if (result != B_OK) {
		BString text(B_TRANSLATE("It couldn't be made."));
		text << "\n" << strerror(result);
		(new BAlert("context", text.String(), B_TRANSLATE("OK")))->Go(NULL);
		return;
	}
	_Set(links, made);
	_Open(made);
}


void
ContextBinding::_Open(const entry_ref& ref)
{
	BMessage open(B_REFS_RECEIVED);
	open.AddRef("refs", &ref);
	be_app->PostMessage(&open);
}


void
ContextBinding::_Rename()
{
	BString name(fName->Text());
	name.Trim();
	if (name == fFolder.name)
		return;
	status_t result = B_BAD_VALUE;
	BEntry entry(&fFolder);
	if (!name.IsEmpty() && name.FindFirst('/') < 0 && name != sen::config::kContextDefault)
		result = entry.Rename(name.String());
	if (result == B_OK)
		result = entry.GetRef(&fFolder);
	if (result != B_OK) {
		fName->SetText(fFolder.name);
		BString text(result == B_FILE_EXISTS ? B_TRANSLATE("There is a context with this name already.")
			: B_TRANSLATE("The context can't have this name."));
		(new BAlert("context", text.String(), B_TRANSLATE("OK")))->Go(NULL);
		return;
	}
	BMessage renamed(kMsgContextRenamed);
	renamed.AddRef("refs", &fFolder);
	Looper()->PostMessage(&renamed);
}


void
ContextBinding::_UpdateStatus()
{
	BView* group = fForm->FindView("shoji:contextStatus");
	if (group == NULL)
		return;
	BString text;
	if (fDefault)
		text = B_TRANSLATE("The default context is everything: it isn't switched to by itself.");
	else {
		BMessage ask(sen::cmd::kContextStatus), reply;
		ask.AddString(sen::key::kContext, fFolder.name);
		if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, kTimeout, kTimeout) == B_OK)
			text = reply.GetString(sen::key::kDetail, "");
	}
	// (one line for the time and one for the place; no line, no room for it)
	std::vector<BString> lines;
	for (int32 from = 0; from < text.Length();) {
		int32 end = text.FindFirst('\n', from);
		if (end < 0)
			end = text.Length();
		if (end > from)
			lines.push_back(BString(text.String() + from, end - from));
		from = end + 1;
	}
	const bool resized = lines.size() != fStatus.size();
	while (fStatus.size() > lines.size()) {
		fStatus.back()->RemoveSelf();
		delete fStatus.back();
		fStatus.pop_back();
	}
	while (fStatus.size() < lines.size()) {
		BStringView* line = new BStringView("status", "");
		line->SetTruncation(B_TRUNCATE_END);
		line->SetExplicitMinSize(BSize(100, B_SIZE_UNSET));
		line->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
		group->AddChild(line);
		fStatus.push_back(line);
	}
	for (size_t i = 0; i < lines.size(); i++) {
		if (lines[i] != fStatus[i]->Text()) {
			fStatus[i]->SetText(lines[i].String());
			fStatus[i]->SetToolTip(lines[i].String());
		}
	}
	if (resized && Looper() != NULL)
		Looper()->PostMessage(kMsgContextResized);
}

}	// namespace shoji
