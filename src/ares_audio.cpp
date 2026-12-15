// SPDX-License-Identifier: BSD-4-Clause
// Ares's sound loading in the native Yuri's Revenge (ares/README.md): ported from Antares
// (vendor/antares/src/Misc/Audio.cpp/.h Audio_Load 0x4011C0, VocClassData_AddSample 0x4064A0,
// IDXContainer_LoadSample 0x4016F0, AudioIndex_GetSampleInformation 0x401640; AudioBag, AudioLuggage,
// LooseAudioCache), Copyright (c) 2008+, All Ares Contributors.
//   More than one sound bag: audio.idx/.bag, then ares.idx/.bag, then audio01 .. audio99 (any found in the
//   mixes or the folder). A sample in a later bag replaces one of the same name in an earlier bag.
//   Loose sounds: a [SoundList] sample no bag has is looked for as <name>.wav (a mix or the folder) when it
//   is first played; it is read as a wave file (PCM or IMA ADPCM).
// Antares tells a loose sound from a bag's by its index being a pointer to its name (at or above 0x10000);
// here pointers are wider than an index, so a loose sound's index is 0x10000 + its place in a table.
#include "always.h"
#include "audbag.h"
#include "audsrc.h"
#include "ccfile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ares_hooks.h"

namespace ares {
namespace {
enum { LOOSE_BASE = 0x10000, LOOSE_NAME = 32, BAG_MAX = 101 };

bool logging() { return getenv("RA2_NATIVE_ARES_LOG") != NULL; }
int told = 0;

void say(char const *text, char const *name, int number)
{
    if (!logging() || told >= 12) return;
    ++told;
    fprintf(stderr, "ares: audio: %s %s (%d)\n", text, name ? name : "", number);
}

// The open bags (AudioLuggage::Bags) and, for each sample of the merged index, the bag it is in
// (AudioLuggage::Files).
CCFileClass *bags[BAG_MAX];
int bag_count = 0;
CCFileClass **sample_bag = NULL;
int sample_count = 0;

// LooseAudioCache: a loose sound's name and, once read, its wave format, data offset and size.
struct Loose {
    char name[LOOSE_NAME];
    int offset;
    int size;        // -1: not read yet (or no file)
    bool read;
    AudioFormat format;
};
Loose *loose = NULL;
int loose_count = 0, loose_room = 0;

struct Found {
    AudioIDXEntry entry;
    int bag;
    int order;
};

int compare_found(void const *a, void const *b)
{
    Found const *x = (Found const *)a;
    Found const *y = (Found const *)b;
    int c = strncasecmp(x->entry.Name, y->entry.Name, sizeof x->entry.Name);
    if (c) return c;
    return x->order - y->order;
}

// AudioBag::Open: one idx/bag pair, its entries appended to list.
void open_bag(char const *base, Found *&list, int &count, int &room)
{
    if (bag_count >= BAG_MAX) return;
    char name[64];
    snprintf(name, sizeof name, "%s.idx", base);
    CCFileClass index(name);
    if (!index.Is_Available()) return;
    snprintf(name, sizeof name, "%s.bag", base);
    CCFileClass *bag = new (ra2port::factory_alloc) CCFileClass(name);
    if (!bag->Is_Available() || !index.Open(FileClass::READ) || !bag->Open(FileClass::READ)) {
        delete bag;
        return;
    }
    struct {
        unsigned Magic;
        unsigned Version;
        int Count;
    } header;
    if (index.Read(&header, 12) != 12 || header.Count < 0) {
        delete bag;
        return;
    }
    int added = 0;
    for (int i = 0; i < header.Count; ++i) {
        AudioIDXEntry entry;
        memset(&entry, 0, sizeof entry);
        int want = header.Version == 1 ? 0x20 : (int)sizeof entry;   // the game's own test (AudioIDXData::Create)
        if (index.Read(&entry, want) != want) break;
        if (header.Version == 1) entry.ChunkSize = 0;
        if (count == room) {
            room = room ? room * 2 : 1024;
            list = (Found *)realloc(list, sizeof(Found) * (size_t)room);
        }
        list[count].entry = entry;
        list[count].bag = bag_count;
        list[count].order = count;
        ++count;
        ++added;
    }
    bags[bag_count++] = bag;
    say("bag", base, added);
}

Loose *loose_of(int index)
{
    int i = index - LOOSE_BASE;
    return (i >= 0 && i < loose_count) ? &loose[i] : NULL;
}
}  // namespace

// AudioIDXData::Create's place (Antares Audio_Load / AudioLuggage::Create): every bag's index, merged.
AudioIDXData *audio_create(char const *filename, char const *path)
{
    (void)filename;
    (void)path;   // Antares leaves the external-path lookup out (SUPPORT_PATH off)
    for (int i = 0; i < bag_count; ++i) delete bags[i];
    bag_count = 0;
    free(sample_bag);
    sample_bag = NULL;
    sample_count = 0;

    Found *list = NULL;
    int count = 0, room = 0;
    open_bag("audio", list, count, room);
    open_bag("ares", list, count, room);
    for (int i = 1; i < 100; ++i) {
        char base[16];
        snprintf(base, sizeof base, "audio%02d", i);
        open_bag(base, list, count, room);
    }
    if (count > 1) qsort(list, (size_t)count, sizeof(Found), compare_found);
    // One entry per name: the last bag's (std::map's assignment in AudioLuggage::Create).
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        if (i + 1 < count && !strncasecmp(list[i].entry.Name, list[i + 1].entry.Name, sizeof list[i].entry.Name)) continue;
        list[kept++] = list[i];
    }

    AudioIDXData *idx = new AudioIDXData;
    memset(idx, 0, sizeof(AudioIDXData));
    idx->SampleCount = kept;
    if (kept > 0) {
        idx->Samples = new AudioIDXEntry[kept];
        sample_bag = (CCFileClass **)malloc(sizeof(CCFileClass *) * (size_t)kept);
        for (int i = 0; i < kept; ++i) {
            idx->Samples[i] = list[i].entry;
            sample_bag[i] = bags[list[i].bag];
        }
    }
    sample_count = kept;
    free(list);
    if (logging()) fprintf(stderr, "ares: audio: %d bags, %d samples\n", bag_count, kept);
    return idx;
}

// VocClass::Audio_Event_Type_Add_Sample, a sample no bag has (Antares VocClassData_AddSample): a loose
// sound's index (the same name gets the same index).
int audio_loose_index(char const *name)
{
    if (!name || !name[0]) return -1;
    for (int i = 0; i < loose_count; ++i)
        if (!strcasecmp(loose[i].name, name)) return LOOSE_BASE + i;
    if (loose_count == loose_room) {
        loose_room = loose_room ? loose_room * 2 : 64;
        loose = (Loose *)realloc(loose, sizeof(Loose) * (size_t)loose_room);
    }
    Loose &l = loose[loose_count];
    memset(&l, 0, sizeof l);
    strncpy(l.name, name, LOOSE_NAME - 1);
    l.offset = -1;
    l.size = -1;
    say("loose sample", name, loose_count);
    return LOOSE_BASE + loose_count++;
}

// AudioIDXData::OpenSample (Antares IDXContainer_LoadSample, AresAudioHelper::GetFile): the sample's file at
// its data, its size in CurrentSampleSize. A loose sound's file is the bag's ExternalFile (closed by
// ClearCurrentSample).
int audio_open_sample(AudioIDXData *idx, int index)
{
    idx->ClearCurrentSample();
    if (Loose *l = loose_of(index)) {
        char name[LOOSE_NAME + 8];
        snprintf(name, sizeof name, "%s.wav", l->name);
        CCFileClass *file = new (ra2port::factory_alloc) CCFileClass(name);
        if (file->Is_Available() && file->Open(FileClass::READ)) {
            if (!l->read) {
                l->read = true;
                AudioFormatInit(&l->format);
                int size = 0;
                if (AudioFormatReadWaveFile(file, &l->format, &size)) {
                    l->size = size;
                    l->offset = file->Seek(0, 1);
                    say("loose sample read", name, size);
                } else {
                    say("not a wave file", name, 0);
                }
            }
        } else {
            delete file;
            file = NULL;
        }
        idx->CurrentSampleFile = file;
        idx->CurrentSampleSize = l->size > 0 ? l->size : 0;
        idx->ExternalFile = file;
        return file && l->size > 0 && file->Seek(l->offset, 0) == l->offset;
    }
    if (index < 0 || index >= idx->SampleCount || index >= sample_count || !sample_bag) return 0;
    AudioIDXEntry const &entry = idx->Samples[index];
    CCFileClass *bag = sample_bag[index];
    idx->CurrentSampleFile = bag;
    idx->CurrentSampleSize = entry.Size;
    return bag && entry.Size && bag->Seek(entry.Offset, 0) == entry.Offset;
}

// AudioIDXData::GetSampleInformation for a loose sound (Antares AudioIndex_GetSampleInformation): its wave
// format, or 22050 Hz 16-bit mono when it could not be read. False for a bag's sample.
bool audio_loose_information(int index, AudioFormat *format)
{
    Loose *l = loose_of(index);
    if (!l || !format) return false;
    if (l->read && l->format.Rate) {
        *format = l->format;
    } else {
        AudioFormatInit(format);
        format->Flags = mAUDIO_FORMAT_PCM;
        format->Compression = AUDIO_COMPRESS_NONE;
        format->Rate = 22050;
        format->Channels = 1;
        format->SampleWidth = 2;
        format->BlockSize = 0;
    }
    return true;
}
}  // namespace ares
