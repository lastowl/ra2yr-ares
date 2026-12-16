// SPDX-License-Identifier: BSD-4-Clause
// ---------------------------------------------------------------------------------------------
// Ares's string tables (ares/README.md), appended to the uicmnds2 unit (it alone declares the
// whole StringTable class). Ported from Antares Misc/CSFLoader.cpp, Copyright (c) 2008+, All Ares
// Contributors. With Ares on:
//   * the tables are made room for 20000 labels and values (CSF_AllocateMemory, 0x734823);
//   * after the game's own file, ares.csf (any language), ares_<language>.csf and
//     stringtable00.csf .. stringtable99.csf are read on top (CSF_LoadExtraFiles, 0x6BD886): a label
//     there adds a string or replaces the one of that name (CSF_AddOrOverrideLabel, 0x734A5F);
//   * Ares's own labels (GUI:PlayMission and the rest of ares.csf) no table has are added in English
//     (Ares reads them from its ares.mix, which the port has none of), a table's own text winning;
//   * a label "NOSTR:<text>" is the text itself, and a missing label is MISSING:'<label>', each made
//     once (CSF_LoadString_1/2, 0x734E83, 0x734EC2; the game made a new string at every lookup).
// ---------------------------------------------------------------------------------------------
#include <stdio.h>
namespace ares { extern bool enabled; }

int Ares_CSF_Count = 0;

namespace {
struct AresDynamicString {
    char *label;
    wchar_t *text;
    bool missing;
    AresDynamicString *next;
};
AresDynamicString *ares_dynamic_strings = NULL;

// The value just read (DAT_00B17F24), decoded and with its spaces tidied as ReadFile does.
void Ares_CSF_Tidy(void)
{
    Decode_String(DAT_00B17F24);
    wchar_t *in = DAT_00B17F24;
    wchar_t previous = 0;
    int line_start = 1;
    wchar_t *out = DAT_00B17F24;
    for (wchar_t c = *in++; c != 0; c = *in++) {
        if (c == ' ') {
            if (previous == c || line_start) continue;
        } else if (c == '\n' || c == '\t') {
            if (previous == ' ') out--;
            *out++ = c;
            line_start = 1;
            previous = c;
            continue;
        }
        *out++ = c;
        previous = c;
        line_start = 0;
    }
    if (previous == ' ') out--;
    *out = 0;
}
}  // namespace

// An extra file's labels merged into the tables (StringTable::ReadFile hands it here once the
// game's own file is in: Ares_CSF_Count > 0).
int __fastcall Ares_CSF_ReadFile(char const * name)
{
    CCFileClass file(name);
    if (!file.Is_Available() || !file.Open()) return 0;
    CSFHeader header;
    if (file.Read(&header, sizeof(header)) != sizeof(header)) return 0;
    int id, count, length;
    while (file.Read(&id, 4) == 4) {
        if (id != CSF_LABEL_SIGNATURE) return 0;
        file.Read(&count, 4);
        file.Read(&length, 4);
        if (length < 0 || length >= 0x1000) return 0;
        if (length != 0) file.Read(DAT_00B1BF38, length);
        DAT_00B1BF38[length] = 0;
        CSFLabel *label = StringTable::LabelCount > 0
            ? (CSFLabel *)bsearch(DAT_00B1BF38, StringTable::Labels, StringTable::LabelCount, sizeof(CSFLabel),
                                  (int (__cdecl *)(const void *, const void *))stricmp)
            : NULL;
        int first;
        if (label) {
            first = label->FirstValueIndex;     // replaced: its first value takes the new text
        } else {
            if (StringTable::LabelCount >= 20000 || StringTable::ValueCount + (count > 0 ? count : 1) > 20000) return 0;
            label = &StringTable::Labels[StringTable::LabelCount++];
            memset(label, 0, sizeof(*label));
            strncpy(label->Name, DAT_00B1BF38, sizeof(label->Name) - 1);
            first = StringTable::ValueCount;
            StringTable::ValueCount += count > 0 ? count : 1;
            label->FirstValueIndex = first;
            label->NumValues = count;
        }
        if (length > StringTable::MaxLabelLen) StringTable::MaxLabelLen = length;
        for (int index = 0; index < count; index++) {
            file.Read(&id, 4);
            if (id != CSF_VALUE_SIGNATURE && id != CSF_EXVALUE_SIGNATURE) return 0;
            file.Read(&length, 4);
            if (length < 0 || length >= 0x1000) return 0;
            if (length != 0) file.Read(DAT_00B17F24, length * 2);
            DAT_00B17F24[length] = 0;
            Ares_CSF_Tidy();
            char extra_text[0x1000];
            int extra_length = 0;
            if (id == CSF_EXVALUE_SIGNATURE) {
                file.Read(&extra_length, 4);
                if (extra_length < 0 || extra_length >= (int)sizeof(extra_text)) return 0;
                if (extra_length != 0) file.Read(extra_text, extra_length);
                extra_text[extra_length] = 0;
            }
            // A replaced label keeps its one value slot (Ares: one value a label, as RA2's files have).
            if (index >= (label->NumValues > count ? label->NumValues : count)) continue;
            int slot = first + index;
            if (slot >= StringTable::ValueCount) continue;
            if (StringTable::Values[slot]) ::operator delete(StringTable::Values[slot]);
            StringTable::Values[slot] = (wchar_t *)::operator new((wcslen(DAT_00B17F24) + 1) * sizeof(wchar_t));
            wcscpy(StringTable::Values[slot], DAT_00B17F24);
            if (StringTable::ExtraValues[slot]) {
                ::operator delete(StringTable::ExtraValues[slot]);
                StringTable::ExtraValues[slot] = NULL;
            }
            if (extra_length != 0) {
                StringTable::ExtraValues[slot] = (char *)::operator new(extra_length + 1);
                strcpy(StringTable::ExtraValues[slot], extra_text);
            }
        }
    }
    return 1;
}

namespace {
int Ares_CSF_Load_Additional(char const * name, bool any_language)
{
    if (!StringTable::IsLoaded || !StringTable::Labels || !name || !*name) return 0;
    {
        CCFileClass file(name);
        if (!file.Is_Available() || !file.Open()) return 0;
        CSFHeader header;
        if (file.Read(&header, sizeof(header)) != sizeof(header)) return 0;
        if (header.Signature != CSF_SIGNATURE || header.CSFVersion < 2) return 0;
        if (!(header.Language == StringTable::Language || (int)header.Language == -1 || any_language)) return 0;
    }
    ++Ares_CSF_Count;
    int labels = StringTable::LabelCount;
    StringTable::ReadFile(name);
    qsort(StringTable::Labels, StringTable::LabelCount, sizeof(CSFLabel), (int (__cdecl *)(const void *, const void *))stricmp);
    fprintf(stderr, "ares: %s read (%d labels, %d new)\n", name, StringTable::LabelCount, StringTable::LabelCount - labels);
    return 1;
}
}  // namespace

extern "C" bool ra2port_mod_string(int index, const char **label, const char **text);   // port_core.cpp: mod.ini [Strings]

namespace {
// UTF-8 to the table's wide characters (the Basic Multilingual Plane; anything else a '?').
wchar_t *Ares_CSF_Wide(char const * text)
{
    size_t n = strlen(text);
    wchar_t *out = (wchar_t *)::operator new((n + 1) * sizeof(wchar_t));
    size_t at = 0;
    for (unsigned char const *p = (unsigned char const *)text; *p;) {
        unsigned c = *p++;
        if (c >= 0xE0 && c < 0xF0 && p[0] && p[1]) { c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
        else if (c >= 0xC0 && c < 0xE0 && p[0]) { c = (c & 0x1F) << 6 | (p[0] & 0x3F); p += 1; }
        else if (c >= 0x80) { c = '?'; while ((*p & 0xC0) == 0x80) ++p; }
        out[at++] = (wchar_t)c;
    }
    out[at] = 0;
    return out;
}

// Ares's own labels (the ares.csf in Ares's ares.mix, which the port does not have): each one no table read
// has is added with Ares's English text, so a mod's CSF (or mod.ini [Strings]) still has the last word.
const struct { char const *label; char const *text; } Ares_CSF_Builtin[] = {
    {"GUI:PlayMission", "Play"},
    {"GUI:SelectCampaign", "Select your Campaign"},
    {"GUI:UrbanAreas", "Create Urban Areas"},
    {"NAME:Desert", "Desert"},
    {"STT:MultiEngineer", "Engineers can capture damaged buildings only."},
    {"STT:RMGUrbanAreas", "Choose whether urban areas will be present on the map."},
    {"STT:PlayerColorBrown", "Choose this to be brown."},
    {"STT:PlayerColorCharcoal", "Choose this to be dark grey."},
    {"STT:PlayerColorLightBlue", "Choose this to be light blue."},
    {"STT:PlayerColorLime", "Choose this to be lime."},
    {"STT:PlayerColorTeal", "Choose this to be teal."},
    {"STT:PlayerColorLilac", "Choose this to be lilac."},
    {"TXT_COMMAND_DISABLED", "The %s command is not available."},
    {"TXT_RELEASE", "Launch"},
    {"TXT_RELEASE_NOTE", ""},
    {"TXT_SCRNCAP_DESC", "Take a snapshot of the game screen. (Saved as 'SCRN.date-time.BMP' file in Red Alert 2 run directory.)"},
    {"TXT_FAKE", "Fake"},
    {"MSG:CannotFire", "Cannot fire at the moment. Activation aborted."},
};

void Ares_CSF_Builtin_Strings(void)
{
    int added = 0;
    for (size_t n = 0; n < sizeof Ares_CSF_Builtin / sizeof Ares_CSF_Builtin[0]; ++n) {
        char const *name = Ares_CSF_Builtin[n].label;
        bool have = false;
        for (int at = 0; at < StringTable::LabelCount && !have; ++at)
            have = stricmp(StringTable::Labels[at].Name, name) == 0;
        if (have) continue;
        if (StringTable::LabelCount >= 20000 || StringTable::ValueCount >= 20000) break;
        CSFLabel *label = &StringTable::Labels[StringTable::LabelCount++];
        memset(label, 0, sizeof(*label));
        strncpy(label->Name, name, sizeof(label->Name) - 1);
        int slot = StringTable::ValueCount++;
        label->FirstValueIndex = slot;
        label->NumValues = 1;
        StringTable::Values[slot] = Ares_CSF_Wide(Ares_CSF_Builtin[n].text);
        StringTable::ExtraValues[slot] = NULL;
        int length = (int)strlen(name);
        if (length > StringTable::MaxLabelLen) StringTable::MaxLabelLen = length;
        ++added;
    }
    if (!added) return;
    qsort(StringTable::Labels, StringTable::LabelCount, sizeof(CSFLabel), (int (__cdecl *)(const void *, const void *))stricmp);
    fprintf(stderr, "ares: %d of Ares's own labels added (no table had them)\n", added);
}

// The mod's mod.ini [Strings] over every table read: each label's first value takes the text (a label no table has
// is left out: the menus only ask for the game's own).
void Ares_CSF_Mod_Strings(void)
{
    const char *name = NULL, *text = NULL;
    for (int index = 0; ra2port_mod_string(index, &name, &text); ++index) {
        int set = 0;
        for (int at = 0; at < StringTable::LabelCount; ++at) {
            CSFLabel &label = StringTable::Labels[at];
            if (stricmp(label.Name, name) != 0 || label.NumValues < 1) continue;
            int slot = label.FirstValueIndex;
            if (slot < 0 || slot >= StringTable::ValueCount) continue;
            if (StringTable::Values[slot]) ::operator delete(StringTable::Values[slot]);
            StringTable::Values[slot] = Ares_CSF_Wide(text);
            ++set;
        }
        fprintf(stderr, set ? "ares: mod.ini [Strings] %s set\n" : "ares: mod.ini [Strings] %s: no such label, left out\n", name);
    }
}
}  // namespace

// After the game's own file (startup.cpp): the extra files. ok: whether the game's file loaded.
int Ares_CSF_Load_All(int ok)
{
    if (!ares::enabled || !ok) return ok;
    Ares_CSF_Load_Additional("ares.csf", true);
    char name[32];
    CSFLanguage const * language = StringTable::GetLanguage(StringTable::Language);
    snprintf(name, sizeof name, "ares_%s.csf", language && language->Short ? language->Short : "us");
    Ares_CSF_Load_Additional(name, false);
    for (int index = 0; index < 100; ++index) {
        snprintf(name, sizeof name, "stringtable%02d.csf", index);
        Ares_CSF_Load_Additional(name, false);
    }
    Ares_CSF_Builtin_Strings();
    Ares_CSF_Mod_Strings();
    return ok;
}

// "NOSTR:" text (missing: false) or a missing label's MISSING:'<label>' (missing: true), made once.
wchar_t const * Ares_CSF_Special(char const * label, bool missing)
{
    for (AresDynamicString *seen = ares_dynamic_strings; seen; seen = seen->next)
        if (seen->missing == missing && !strcmp(seen->label, label)) return seen->text;
    AresDynamicString *s = (AresDynamicString *)::operator new(sizeof(AresDynamicString));
    size_t n = strlen(label);
    s->label = (char *)::operator new(n + 1);
    strcpy(s->label, label);
    s->text = (wchar_t *)::operator new((n + 16) * sizeof(wchar_t));
    size_t at = 0;
    if (missing) for (char const *p = "MISSING:'"; *p; ++p) s->text[at++] = (unsigned char)*p;
    for (size_t i = 0; i < n; ++i) s->text[at++] = (unsigned char)label[i];
    if (missing) s->text[at++] = '\'';
    s->text[at] = 0;
    s->missing = missing;
    s->next = ares_dynamic_strings;
    ares_dynamic_strings = s;
    return s->text;
}
