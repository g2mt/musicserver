#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>

#include "bindings.h"

static std::string join_string_list(const TagLib::StringList &values) {
  std::string result;
  for (auto it = values.begin(); it != values.end(); ++it) {
    if (!result.empty())
      result += "; ";
    result += (*it).toCString(true);
  }
  return result;
}

// Appends a key/value pair to the property arena, growing both the property
// array and the arena as needed. Existing key/value pointers are rebased when
// the arena grows.
static bool append_property(TrackMetadataExtended *metadata,
                            int *propertiesCapacity,
                            std::size_t *arenaSize,
                            std::size_t *arenaCapacity,
                            const std::string &key,
                            const std::string &value) {
  if (metadata->propertiesLength >= *propertiesCapacity) {
    int newCapacity = *propertiesCapacity == 0 ? 8 : *propertiesCapacity * 2;
    Property *newProperties = static_cast<Property *>(
        realloc(metadata->properties, sizeof(Property) * newCapacity));
    if (!newProperties)
      return false;
    metadata->properties = newProperties;
    *propertiesCapacity = newCapacity;
  }

  const std::size_t needed = key.size() + value.size() + 2;
  if (*arenaSize + needed > *arenaCapacity) {
    std::size_t newCapacity = *arenaCapacity == 0 ? 64 : *arenaCapacity;
    while (newCapacity < *arenaSize + needed)
      newCapacity *= 2;

    char *oldArena = metadata->rawPropertyBytes;
    char *newArena = static_cast<char *>(malloc(newCapacity));
    if (!newArena)
      return false;

    if (oldArena) {
      memcpy(newArena, oldArena, *arenaSize);
      for (int i = 0; i < metadata->propertiesLength; ++i) {
        metadata->properties[i].key =
            newArena + (metadata->properties[i].key - oldArena);
        metadata->properties[i].value =
            newArena + (metadata->properties[i].value - oldArena);
      }
      free(oldArena);
    }

    metadata->rawPropertyBytes = newArena;
    *arenaCapacity = newCapacity;
  }

  char *cursor = metadata->rawPropertyBytes + *arenaSize;
  Property *property = &metadata->properties[metadata->propertiesLength];

  property->key = cursor;
  memcpy(cursor, key.c_str(), key.size() + 1);
  cursor += key.size() + 1;

  property->value = cursor;
  memcpy(cursor, value.c_str(), value.size() + 1);
  cursor += value.size() + 1;

  *arenaSize += needed;
  metadata->propertiesLength++;
  return true;
}

extern "C" {

static const char *FILE_NOT_FOUND_MSG = "file not found";
static const char *UNABLE_TO_READ_MSG = "unable to read file";
static const char *MEMORY_ERROR_MSG = "memory allocation error";

BindingResult MsrvTlLoadTrackMetadata(const char *filepath,
                                      TrackMetadata *metadata) {
  BindingResult result = {nullptr};

  if (!filepath || !metadata) {
    result.err = UNABLE_TO_READ_MSG;
    return result;
  }

  metadata->title = nullptr;
  metadata->artist = nullptr;
  metadata->album = nullptr;
  metadata->trackNumber = 0;

  TagLib::FileRef file(filepath);

  if (file.isNull()) {
    result.err = FILE_NOT_FOUND_MSG;
    return result;
  }

  if (!file.tag()) {
    result.err = UNABLE_TO_READ_MSG;
    return result;
  }

  TagLib::Tag *tag = file.tag();

  auto copy_str = [](const TagLib::String &s) -> char * {
    std::string str = s.isEmpty() ? "" : s.toCString(true);
    char *buf = static_cast<char *>(malloc(str.length() + 1));
    if (buf)
      strcpy(buf, str.c_str());
    return buf;
  };

  metadata->title = copy_str(tag->title());
  metadata->artist = copy_str(tag->artist());
  metadata->album = copy_str(tag->album());
  metadata->trackNumber = static_cast<int>(tag->track());

  if (!metadata->title || !metadata->artist || !metadata->album) {
    MsrvTlFreeTrackMetadata(metadata);
    result.err = MEMORY_ERROR_MSG;
    return result;
  }

  return result;
}

void MsrvTlFreeTrackMetadata(TrackMetadata *metadata) {
  if (!metadata)
    return;

  free(metadata->title);
  metadata->title = nullptr;
  free(metadata->artist);
  metadata->artist = nullptr;
  free(metadata->album);
  metadata->album = nullptr;
}

BindingResult
MsrvTlLoadTrackMetadataExtended(const char *filepath,
                                TrackMetadataExtended *metadata) {
  BindingResult result = {nullptr};

  if (!filepath || !metadata) {
    result.err = UNABLE_TO_READ_MSG;
    return result;
  }

  metadata->trackMetadata.title = nullptr;
  metadata->trackMetadata.artist = nullptr;
  metadata->trackMetadata.album = nullptr;
  metadata->trackMetadata.trackNumber = 0;
  metadata->properties = nullptr;
  metadata->propertiesLength = 0;
  metadata->rawPropertyBytes = nullptr;

  result = MsrvTlLoadTrackMetadata(filepath, &metadata->trackMetadata);
  if (result.err)
    return result;

  TagLib::FileRef file(filepath);
  if (file.isNull()) {
    MsrvTlFreeTrackMetadataExtended(metadata);
    result.err = FILE_NOT_FOUND_MSG;
    return result;
  }

  TagLib::PropertyMap propertyMap = file.properties();
  int propertiesCapacity = 0;
  std::size_t arenaSize = 0;
  std::size_t arenaCapacity = 0;

  for (auto it = propertyMap.begin(); it != propertyMap.end(); ++it) {
    std::string key = (*it).first.toCString(true);
    std::string value = join_string_list((*it).second);
    if (!append_property(metadata, &propertiesCapacity, &arenaSize,
                         &arenaCapacity, key, value)) {
      MsrvTlFreeTrackMetadataExtended(metadata);
      result.err = MEMORY_ERROR_MSG;
      return result;
    }
  }

  if (TagLib::AudioProperties *audio = file.audioProperties()) {
    if (!append_property(metadata, &propertiesCapacity, &arenaSize,
                         &arenaCapacity, "AUDIO_LENGTH",
                         std::to_string(audio->lengthInSeconds())) ||
        !append_property(metadata, &propertiesCapacity, &arenaSize,
                         &arenaCapacity, "AUDIO_BITRATE",
                         std::to_string(audio->bitrate())) ||
        !append_property(metadata, &propertiesCapacity, &arenaSize,
                         &arenaCapacity, "AUDIO_SAMPLE_RATE",
                         std::to_string(audio->sampleRate())) ||
        !append_property(metadata, &propertiesCapacity, &arenaSize,
                         &arenaCapacity, "AUDIO_CHANNELS",
                         std::to_string(audio->channels()))) {
      MsrvTlFreeTrackMetadataExtended(metadata);
      result.err = MEMORY_ERROR_MSG;
      return result;
    }
  }

  return result;
}

void MsrvTlFreeTrackMetadataExtended(TrackMetadataExtended *metadata) {
  if (!metadata)
    return;

  MsrvTlFreeTrackMetadata(&metadata->trackMetadata);
  free(metadata->properties);
  metadata->properties = nullptr;
  metadata->propertiesLength = 0;
  free(metadata->rawPropertyBytes);
  metadata->rawPropertyBytes = nullptr;
}

BindingResult MsrvTlExtractCoverArt(const char *filepath, CoverArt *coverArt) {
  BindingResult result = {nullptr};

  if (!filepath || !coverArt) {
    result.err = UNABLE_TO_READ_MSG;
    return result;
  }

  coverArt->data = nullptr;
  coverArt->dataLength = 0;
  coverArt->mimeType = nullptr;

  TagLib::FileRef file(filepath);
  if (file.isNull()) {
    result.err = FILE_NOT_FOUND_MSG;
    return result;
  }

  auto pictures = file.complexProperties("PICTURE");
  if (pictures.isEmpty())
    return result; // no cover art, not an error

  const auto &pic = pictures.front();

  auto dataIt = pic.find("data");
  auto mimeIt = pic.find("mimeType");
  if (dataIt == pic.end() || mimeIt == pic.end())
    return result; // malformed picture property, treat as no cover art

  const TagLib::ByteVector &bytes = (*dataIt).second.toByteVector();
  std::string mime = (*mimeIt).second.toString().toCString(true);

  if (bytes.size() == 0)
    return result;

  coverArt->data = static_cast<unsigned char *>(malloc(bytes.size()));
  if (!coverArt->data) {
    result.err = MEMORY_ERROR_MSG;
    return result;
  }
  memcpy(coverArt->data, bytes.data(), bytes.size());
  coverArt->dataLength = static_cast<int>(bytes.size());
  coverArt->mimeType = strdup(mime.c_str());
  if (!coverArt->mimeType) {
    free(coverArt->data);
    coverArt->data = nullptr;
    result.err = MEMORY_ERROR_MSG;
    return result;
  }

  return result;
}

void MsrvTlFreeCoverArt(CoverArt *coverArt) {
  if (!coverArt)
    return;
  free(coverArt->data);
  coverArt->data = nullptr;
  free(coverArt->mimeType);
  coverArt->mimeType = nullptr;
  coverArt->dataLength = 0;
}

} // extern "C"
