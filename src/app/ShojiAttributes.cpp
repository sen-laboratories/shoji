/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */

#include <MimeType.h>
#include <CheckBox.h>
#include <Font.h>
#include <InterfaceDefs.h>
#include <TextControl.h>
#include <TextView.h>
#include <ToolTip.h>
#include <fs_attr.h>

#include <cerrno>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <map>
#include <type_traits>

#include <sen/SenAttrValues.h>
#include <sen/SenRecurrence.h>
#include <sen/SenTimeAttributes.h>

#include "ShojiAttributes.h"
#include "ShojiDateControl.h"
#include "ShojiDateTimeControl.h"
#include "ShojiDuration.h"
#include "ShojiDurationControl.h"
#include "ShojiListControl.h"

namespace shoji {

static const ssize_t kMaxAttributeSize = 64 * 1024;
static const char* kTimeFormat = "%Y-%m-%d %H:%M:%S";
static const char* kDateFormat = "%Y-%m-%d";
static const int64 kSecondsPerDay = 86400;

// midnight UTC of a day of the proleptic Gregorian calendar (days_from_civil of Howard Hinnant; Haiku has no timegm)
static time_t MidnightUtc(const struct tm& day)
{
    const int month = day.tm_mon + 1;
    const int y = month <= 2 ? day.tm_year + 1900 - 1 : day.tm_year + 1900;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yearOfEra = y - era * 400;
    const int dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day.tm_mday - 1;
    const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return (time_t)(((int64)era * 146097 + dayOfEra - 719468) * kSecondsPerDay);
}

bool IsSupportedType(type_code type)
{
    switch (type) {
        case B_STRING_TYPE:
        case B_MIME_STRING_TYPE:
        case B_BOOL_TYPE:
        case B_INT8_TYPE:
        case B_INT16_TYPE:
        case B_INT32_TYPE:
        case B_INT64_TYPE:
        case B_UINT8_TYPE:
        case B_UINT16_TYPE:
        case B_UINT32_TYPE:
        case B_UINT64_TYPE:
        case B_FLOAT_TYPE:
        case B_DOUBLE_TYPE:
        case B_TIME_TYPE:
            return true;
        default:
            return false;
    }
}

void AttributesFromMimeInfo(const BMessage& attrInfo, ShojiAttributeList* attrs)
{
    const char* name;
    for (int32 i = 0; attrInfo.FindString("attr:name", i, &name) == B_OK; i++) {
        bool known = false;
        for (const ShojiAttribute& attr : *attrs) {
            if (attr.name == name) {
                known = true;
                break;
            }
        }
        if (known)
            continue;

        ShojiAttribute attr;
        attr.name = name;
        attr.viewable = false;
        attrInfo.FindBool("attr:viewable", i, &attr.viewable);

        const char* label = NULL;
        attrInfo.FindString("attr:public_name", i, &label);
        attr.label = (label != NULL && label[0] != '\0') ? label : name;

        int32 type = B_STRING_TYPE;
        attrInfo.FindInt32("attr:type", i, &type);
        attr.type = (type_code)type;

        attr.editable = false;
        attrInfo.FindBool("attr:editable", i, &attr.editable);
        attr.list = sen::ListConfigAt(attrInfo, i);
        attr.description = sen::DescriptionAt(attrInfo, i);

        attrs->push_back(attr);
    }
}

static bool IsInternalAttribute(const char* name)
{
    static const char* prefixes[] = { "BEOS:", "SYS:", "_trk/", "SEN:" };
    for (const char* prefix : prefixes) {
        if (strncmp(name, prefix, strlen(prefix)) == 0)
            return true;
    }
    return false;
}

void AttributesOfFile(BNode& node, ShojiAttributeList* attrs)
{
    char name[B_ATTR_NAME_LENGTH];
    node.RewindAttrs();
    while (node.GetNextAttrName(name) == B_OK) {
        if (IsInternalAttribute(name))
            continue;

        bool known = false;
        for (const ShojiAttribute& attr : *attrs) {
            if (attr.name == name) {
                known = true;
                break;
            }
        }
        attr_info info;
        if (known || node.GetAttrInfo(name, &info) != B_OK || !IsSupportedType(info.type) || info.size > kMaxAttributeSize)
            continue;

        ShojiAttribute attr;
        attr.name = name;
        attr.label = name;
        attr.type = info.type;
        attr.viewable = true;
        attr.editable = true;
        attrs->push_back(attr);
    }
}

// --- reading: attribute data to text

template<typename T>
static bool Fetch(const uint8* data, ssize_t size, T* value)
{
    if (size != (ssize_t)sizeof(T))
        return false;
    memcpy(value, data, sizeof(T));
    return true;
}

template<typename T>
static status_t FormatNumber(const uint8* data, ssize_t size, const char* format, BString* text)
{
    T value;
    if (!Fetch(data, size, &value))
        return B_BAD_DATA;

    char buffer[64];
    if constexpr (std::is_floating_point<T>::value)
        snprintf(buffer, sizeof(buffer), format, (double)value);
    else if constexpr (std::is_signed<T>::value)
        snprintf(buffer, sizeof(buffer), format, (long long)value);
    else
        snprintf(buffer, sizeof(buffer), format, (unsigned long long)value);

    text->SetTo(buffer);
    return B_OK;
}

static status_t FormatValue(type_code type, const uint8* data, ssize_t size, BString* text)
{
    switch (type) {
        case B_STRING_TYPE:
        case B_MIME_STRING_TYPE:		// (a MIME type is a string: the semantic type META:TYPE)
            text->SetTo((const char*)data, strnlen((const char*)data, size));
            return B_OK;
        case B_BOOL_TYPE:
            if (size < 1)
                return B_BAD_DATA;
            text->SetTo(data[0] != 0 ? "1" : "0");
            return B_OK;
        case B_INT8_TYPE:   return FormatNumber<int8>(data, size, "%lld", text);
        case B_INT16_TYPE:  return FormatNumber<int16>(data, size, "%lld", text);
        case B_INT32_TYPE:  return FormatNumber<int32>(data, size, "%lld", text);
        case B_INT64_TYPE:  return FormatNumber<int64>(data, size, "%lld", text);
        case B_UINT8_TYPE:  return FormatNumber<uint8>(data, size, "%llu", text);
        case B_UINT16_TYPE: return FormatNumber<uint16>(data, size, "%llu", text);
        case B_UINT32_TYPE: return FormatNumber<uint32>(data, size, "%llu", text);
        case B_UINT64_TYPE: return FormatNumber<uint64>(data, size, "%llu", text);
        case B_FLOAT_TYPE:  return FormatNumber<float>(data, size, "%.7g", text);
        case B_DOUBLE_TYPE: return FormatNumber<double>(data, size, "%.15g", text);
        case B_TIME_TYPE: {
            // 32 or 64 bit, depending on who wrote it
            int64 seconds;
            if (size == (ssize_t)sizeof(int32)) {
                int32 value;
                memcpy(&value, data, sizeof(value));
                seconds = value;
            } else if (size == (ssize_t)sizeof(int64)) {
                memcpy(&seconds, data, sizeof(seconds));
            } else {
                return B_BAD_DATA;
            }
            // a value at midnight UTC is a calendar day (what SEN plugins store for a publication or birth date):
            // shown as the date, not as a time of day that moves with the time zone
            const bool isDate = seconds % kSecondsPerDay == 0;
            time_t time = (time_t)seconds;
            struct tm parts;
            char buffer[64];
            if (seconds >= 0 && (isDate ? gmtime_r(&time, &parts) : localtime_r(&time, &parts)) != NULL) {
                strftime(buffer, sizeof(buffer), isDate ? kDateFormat : kTimeFormat, &parts);
            } else {
                // (before 1970 Haiku's localtime and gmtime fail: the calendar is counted here, on the clock of the zone as the zone is now)
                const long long clock = isDate ? seconds : seconds + sen::timeattr::LocalOffsetAt(seconds);
                long long days = clock / kSecondsPerDay, rest = clock % kSecondsPerDay;
                if (rest < 0) {
                    rest += kSecondsPerDay;
                    days--;
                }
                long long year;
                int month, day;
                sen::edtf::detail::CivilFromDays(days, &year, &month, &day);
                if (isDate)
                    snprintf(buffer, sizeof(buffer), "%04lld-%02d-%02d", year, month, day);
                else
                    snprintf(buffer, sizeof(buffer), "%04lld-%02d-%02d %02d:%02d:%02d", year, month, day, (int)(rest / 3600), (int)(rest % 3600 / 60), (int)(rest % 60));
            }
            text->SetTo(buffer);
            return B_OK;
        }
        default:
            return B_NOT_SUPPORTED;
    }
}

status_t LoadAttribute(BNode& node, ShojiAttribute* attr, BString* text)
{
    text->SetTo("");

    attr_info info;
    status_t status = node.GetAttrInfo(attr->name.String(), &info);
    if (status != B_OK)
        return status;

    attr->type = info.type;
    if (!IsSupportedType(info.type) || info.size > kMaxAttributeSize)
        return B_NOT_SUPPORTED;

    // one byte more, so that a string is terminated even if the stored one is not
    std::vector<uint8> data(info.size + 1, 0);
    ssize_t bytes = node.ReadAttr(attr->name.String(), info.type, 0, data.data(), info.size);
    if (bytes < 0)
        return (status_t)bytes;

    status_t formatted = FormatValue(info.type, data.data(), bytes, text);

    // the start and the end of something: a value that is not exact has its text beside the time (1994-05~, 2026-11-14), which is what is shown while it still gives that moment
    if (formatted == B_OK && info.type == B_TIME_TYPE && sen::timeattr::Find(attr->name.String()) != NULL) {
        long long seconds = 0;
        if (bytes == (ssize_t)sizeof(int32)) {
            int32 value;
            memcpy(&value, data.data(), sizeof(value));
            seconds = value;
        } else if (bytes == (ssize_t)sizeof(int64)) {
            int64 value;
            memcpy(&value, data.data(), sizeof(value));
            seconds = value;
        }
        std::string fuzzy;
        if (sen::timeattr::FuzzyText(node, attr->name.String(), seconds, &fuzzy))
            text->SetTo(fuzzy.c_str());
    }
    return formatted;
}

// --- writing: text to attribute data

static void Append(std::vector<uint8>* data, const void* value, size_t size)
{
    const uint8* bytes = (const uint8*)value;
    data->insert(data->end(), bytes, bytes + size);
}

template<typename T>
static status_t ParseInteger(const char* text, std::vector<uint8>* data)
{
    errno = 0;
    char* end = NULL;
    T value;

    if constexpr (std::is_signed<T>::value) {
        long long parsed = strtoll(text, &end, 10);
        if (errno == ERANGE || parsed < std::numeric_limits<T>::min()
                || parsed > std::numeric_limits<T>::max())
            return B_BAD_VALUE;
        value = (T)parsed;
    } else {
        if (strchr(text, '-') != NULL)  // strtoull accepts a sign
            return B_BAD_VALUE;
        unsigned long long parsed = strtoull(text, &end, 10);
        if (errno == ERANGE || parsed > std::numeric_limits<T>::max())
            return B_BAD_VALUE;
        value = (T)parsed;
    }
    if (end == text || *end != '\0')
        return B_BAD_VALUE;

    Append(data, &value, sizeof(value));
    return B_OK;
}

static status_t ParseValue(type_code type, const char* text, std::vector<uint8>* data)
{
    switch (type) {
        case B_STRING_TYPE:
            Append(data, text, strlen(text) + 1);
            return B_OK;
        case B_MIME_STRING_TYPE: {
            // a MIME type (type/subtype): what is no valid one is not stored; the string is that of the type
            BMimeType mime(text);
            if (mime.InitCheck() != B_OK || mime.Type() == NULL)
                return B_BAD_VALUE;
            Append(data, mime.Type(), strlen(mime.Type()) + 1);
            return B_OK;
        }
        case B_BOOL_TYPE: {
            bool value;
            if (strcmp(text, "1") == 0 || strcasecmp(text, "true") == 0)
                value = true;
            else if (strcmp(text, "0") == 0 || strcasecmp(text, "false") == 0)
                value = false;
            else
                return B_BAD_VALUE;
            Append(data, &value, sizeof(value));
            return B_OK;
        }
        case B_INT8_TYPE:   return ParseInteger<int8>(text, data);
        case B_INT16_TYPE:  return ParseInteger<int16>(text, data);
        case B_INT32_TYPE:  return ParseInteger<int32>(text, data);
        case B_INT64_TYPE:  return ParseInteger<int64>(text, data);
        case B_UINT8_TYPE:  return ParseInteger<uint8>(text, data);
        case B_UINT16_TYPE: return ParseInteger<uint16>(text, data);
        case B_UINT32_TYPE: return ParseInteger<uint32>(text, data);
        case B_UINT64_TYPE: return ParseInteger<uint64>(text, data);
        case B_FLOAT_TYPE:
        case B_DOUBLE_TYPE: {
            errno = 0;
            char* end = NULL;
            double value = strtod(text, &end);
            if (end == text || *end != '\0' || errno == ERANGE || !std::isfinite(value))
                return B_BAD_VALUE;
            if (type == B_FLOAT_TYPE) {
                if (fabs(value) > FLT_MAX)
                    return B_BAD_VALUE;
                float number = (float)value;
                Append(data, &number, sizeof(number));
            } else {
                Append(data, &value, sizeof(value));
            }
            return B_OK;
        }
        case B_TIME_TYPE: {
            // date and time (local time), or just a date (midnight UTC, shown again as the date)
            static const char* formats[] = { kTimeFormat, "%Y-%m-%d %H:%M", kDateFormat };
            for (const char* format : formats) {
                struct tm parts;
                memset(&parts, 0, sizeof(parts));
                parts.tm_isdst = -1;
                const char* rest = strptime(text, format, &parts);
                if (rest == NULL || *rest != '\0')
                    continue;
                time_t time;
                if (format == kDateFormat)
                    time = MidnightUtc(parts);
                else if (parts.tm_year < 70 || (parts.tm_year == 70 && parts.tm_mon == 0 && parts.tm_mday <= 2)) {
                    // (mktime of Haiku does not know the years before 1970, and is a second off at their edge: the clock is counted as the zone has it now)
                    const long long utc = (long long)MidnightUtc(parts) + parts.tm_hour * 3600LL + parts.tm_min * 60LL + parts.tm_sec;
                    time = (time_t)(utc - sen::timeattr::LocalOffsetAt(utc));
                } else
                    time = mktime(&parts);
                if (time == (time_t)-1)
                    return B_BAD_VALUE;
                Append(data, &time, sizeof(time));
                return B_OK;
            }
            return B_BAD_VALUE;
        }
        default:
            return B_NOT_SUPPORTED;
    }
}

status_t StoreAttribute(BNode& node, const ShojiAttribute& attr, const char* text)
{
    if (!IsSupportedType(attr.type))
        return B_NOT_SUPPORTED;

    // the start and the end of something take a day, a time, or a time that is not exact (1994-05~, 202X): the time is stored with the text of such a value beside it
    if (attr.type == B_TIME_TYPE && sen::timeattr::Find(attr.name.String()) != NULL)
        return sen::timeattr::Store(node, attr.name.String(), text);

    BString value(text);
    if (attr.type != B_STRING_TYPE)
        value.Trim();

    // a duration is an ISO 8601 text: what the user typed as a clock time has been made one, anything else is no value for it
    if (attr.type == B_STRING_TYPE && IsDurationAttribute(attr.name.String())) {
        value.Trim();
        if (!value.IsEmpty() && !IsIsoDuration(value.String()))
            return B_BAD_VALUE;
    }

    // an empty value is no value: do not leave empty attributes behind
    if (value.IsEmpty() && attr.type != B_BOOL_TYPE) {
        status_t status = node.RemoveAttr(attr.name.String());
        if (status == B_ENTRY_NOT_FOUND)
            status = B_OK;
        // how a thing repeats: no words say that it does not repeat (SenRecurrence.h)
        if (status == B_OK && sen::recurrence::IsWordsAttribute(attr.name.String()))
            sen::recurrence::SyncFromText(node, "");
        return status;
    }

    std::vector<uint8> data;
    status_t status = ParseValue(attr.type, value.String(), &data);
    if (status != B_OK)
        return status;

    // written at offset 0, which also replaces a longer value
    ssize_t written = node.WriteAttr(attr.name.String(), attr.type, 0, data.data(), data.size());
    if (written < 0)
        return (status_t)written;
    if (written != (ssize_t)data.size())
        return B_IO_ERROR;
    // how a thing repeats is said in words (Repeats) and as a rule that programs read: the rule follows the words (SenRecurrence.h)
    if (sen::recurrence::IsWordsAttribute(attr.name.String()))
        sen::recurrence::SyncFromText(node, value.String());
    return B_OK;
}

// --- snapshots

status_t SnapshotAttribute(BNode& node, const char* name, ShojiAttributeSnapshot* snapshot)
{
    *snapshot = ShojiAttributeSnapshot();

    attr_info info;
    status_t status = node.GetAttrInfo(name, &info);
    if (status == B_ENTRY_NOT_FOUND)
        return B_OK;
    if (status != B_OK)
        return status;
    if (info.size > kMaxAttributeSize)
        return B_NOT_SUPPORTED;

    snapshot->data.resize(info.size);
    ssize_t bytes = node.ReadAttr(name, info.type, 0, snapshot->data.data(), info.size);
    if (bytes < 0)
        return (status_t)bytes;

    snapshot->data.resize(bytes);
    snapshot->present = true;
    snapshot->type = info.type;
    return B_OK;
}

bool SnapshotMatches(BNode& node, const char* name, const ShojiAttributeSnapshot& snapshot)
{
    ShojiAttributeSnapshot current;
    if (SnapshotAttribute(node, name, &current) != B_OK)
        return false;

    return current.present == snapshot.present && current.type == snapshot.type && current.data == snapshot.data;
}

status_t RestoreAttribute(BNode& node, const char* name, const ShojiAttributeSnapshot& snapshot)
{
    if (!snapshot.present) {
        status_t status = node.RemoveAttr(name);
        return status == B_ENTRY_NOT_FOUND ? B_OK : status;
    }

    ssize_t written = node.WriteAttr(name, snapshot.type, 0, snapshot.data.data(), snapshot.data.size());
    if (written < 0)
        return (status_t)written;
    return written == (ssize_t)snapshot.data.size() ? B_OK : B_IO_ERROR;
}

// --- controls

namespace {
// the text fields whose values stand for something else that is stored (the service of an account: Bluesky for https://bsky.app)
std::map<BView*, sen::attrvalues::Values> sStoredForms;
}

void SetStoredForms(BView* view, const sen::attrvalues::Values& values)
{
    if (view == NULL)
        return;
    if (!sen::attrvalues::HasStoredForms(values)) {
        sStoredForms.erase(view);
        return;
    }
    // (what the field shows now is what the file has: it is shown in its own form)
    BString stored;
    const bool had = GetControlValue(view, &stored);
    sStoredForms[view] = values;
    if (had)
        SetControlValue(view, stored.String());
}

void ForgetStoredForms(BView* view)
{
    sStoredForms.erase(view);
}

bool GetControlValue(BView* view, BString* text)
{
    if (ShojiListControl* list = dynamic_cast<ShojiListControl*>(view)) {
        *text = list->ListText();
        return true;
    }
    if (ShojiDurationControl* duration = dynamic_cast<ShojiDurationControl*>(view)) {
        *text = duration->Duration();
        return true;
    }
    if (BTextControl* textControl = dynamic_cast<BTextControl*>(view)) {
        std::map<BView*, sen::attrvalues::Values>::const_iterator forms = sStoredForms.find(view);
        BString typed(textControl->Text());
        if (forms != sStoredForms.end())
            text->SetTo(sen::attrvalues::StoredText(forms->second, typed.Trim().String()).c_str());
        else
            text->SetTo(textControl->Text());
        return true;
    }
    if (BCheckBox* checkBox = dynamic_cast<BCheckBox*>(view)) {
        text->SetTo(checkBox->Value() == B_CONTROL_ON ? "1" : "0");
        return true;
    }
    if (ShojiDateControl* date = dynamic_cast<ShojiDateControl*>(view)) {
        *text = date->DateText();
        return true;
    }
    if (ShojiDateTimeControl* dateTime = dynamic_cast<ShojiDateTimeControl*>(view)) {
        *text = dateTime->DateTimeText();
        return true;
    }
    return false;
}

bool SetControlValue(BView* view, const char* text)
{
    if (ShojiListControl* list = dynamic_cast<ShojiListControl*>(view)) {
        // (the values are shown again only if the text is not what the list has: the user may be in the middle of editing)
        if (list->ListText() != text)
            list->SetListText(text);
        return true;
    }
    if (ShojiDurationControl* duration = dynamic_cast<ShojiDurationControl*>(view)) {
        // (SetDuration() shows the clock time, and does nothing if that is what is shown: what was typed as 1:55:00 becomes 01:55:00 once it is stored)
        duration->SetDuration(text);
        return true;
    }
    if (BTextControl* textControl = dynamic_cast<BTextControl*>(view)) {
        // (a stored form is shown as its value: Bluesky)
        std::string shown(text != NULL ? text : "");
        std::map<BView*, sen::attrvalues::Values>::const_iterator forms = sStoredForms.find(view);
        if (forms != sStoredForms.end())
            shown = sen::attrvalues::ShownText(forms->second, shown.c_str());
        // leave the caret alone if there is nothing to change
        if (strcmp(textControl->Text(), shown.c_str()) != 0)
            textControl->SetText(shown.c_str());
        return true;
    }
    if (BCheckBox* checkBox = dynamic_cast<BCheckBox*>(view)) {
        checkBox->SetValue(strcmp(text, "1") == 0 ? B_CONTROL_ON : B_CONTROL_OFF);
        return true;
    }
    if (ShojiDateTimeControl* dateTime = dynamic_cast<ShojiDateTimeControl*>(view)) {
        // (a value that is not a day or a time (a fuzzy one) stays out: the control only holds what it can show)
        dateTime->SetDateTimeText(text);
        return true;
    }
    if (ShojiDateControl* date = dynamic_cast<ShojiDateControl*>(view)) {
        // (a value that is not a date stays out: the control only holds dates)
        if (ShojiDateControl::IsDateText(text) && date->DateText() != text)
            date->SetDateText(text);
        else if (text[0] == '\0' && date->Unsettable())
            date->SetUnset();		// (the day was removed, here or elsewhere)
        return true;
    }
    return false;
}


void SetControlEditable(BControl* control, bool editable)
{
    BTextControl* textControl = dynamic_cast<BTextControl*>(control);
    if (textControl == NULL) {
        control->SetEnabled(editable);
        return;
    }
    // (the colours of a disabled BTextControl: see BTextControl::_UpdateTextViewColors)
    BTextView* view = textControl->TextView();
    view->MakeEditable(editable);
    const rgb_color panel = ui_color(B_PANEL_BACKGROUND_COLOR);
    rgb_color text = ui_color(B_DOCUMENT_TEXT_COLOR);
    rgb_color background = ui_color(B_DOCUMENT_BACKGROUND_COLOR);
    if (!editable) {
        text = mix_color(text, panel, 128);
        background = mix_color(background, panel, 128);
    }
    BFont font;
    view->GetFontAndColor(0, &font);
    view->SetFontAndColor(&font, B_FONT_ALL, &text);
    view->SetViewColor(background);
    view->SetLowColor(background);
    view->Invalidate();
}

void SetFieldHelp(BView* view, const char* help)
{
    if (view == NULL || help == NULL || help[0] == '\0')
        return;
    BString own;
    if (BTextToolTip* tip = dynamic_cast<BTextToolTip*>(view->ToolTip()))
        own = tip->Text();
    if (own.IsEmpty() || own == help)
        view->SetToolTip(help);
    else if (own.FindFirst(help) < 0) {
        BString text(help);
        text << "\n\n" << own;
        view->SetToolTip(text.String());
    }
    for (int32 i = 0; BView* child = view->ChildAt(i); i++)
        SetFieldHelp(child, help);
}

}   // namespace shoji
