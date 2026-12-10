#ifndef TAGLIB_BINDINGS_H
#define TAGLIB_BINDINGS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  const char *err; // static string error message, nullptr if no error
} BindingResult;

typedef struct {
  char *title;
  char *artist;
  char *album;
  int trackNumber;
} TrackMetadata;

/*
 * A single extended metadata property.
 *
 * Both key and value point into TrackMetadataExtended.rawPropertyBytes and
 * must not be freed individually. Multiple values for the same TagLib
 * property are joined with "; ".
 */
typedef struct {
  char *key;
  char *value;
} Property;

/*
 * Extended track metadata.
 *
 * trackMetadata MUST be the first field so that a pointer to this struct can
 * also be used as a pointer to TrackMetadata.
 *
 * properties is a dynamically grown array; only the first propertiesLength
 * entries are valid. All key/value strings are allocated inside the single
 * arena buffer rawPropertyBytes, so freeing this struct only requires freeing
 * properties and rawPropertyBytes (and the strings owned by trackMetadata).
 *
 * In addition to the normal TagLib property keys (TITLE, ARTIST, ...), the
 * following synthetic audio property keys are included:
 *   AUDIO_LENGTH       duration in seconds
 *   AUDIO_BITRATE      bitrate in kbps
 *   AUDIO_SAMPLE_RATE  sample rate in Hz
 *   AUDIO_CHANNELS     channel count
 */
typedef struct {
  TrackMetadata trackMetadata;
  Property *properties;
  int propertiesLength;
  char *rawPropertyBytes;
} TrackMetadataExtended;

typedef struct {
  unsigned char *data;
  int dataLength;
  char *mimeType;
} CoverArt;

// Load track metadata from file
BindingResult MsrvTlLoadTrackMetadata(const char *filepath,
                                      TrackMetadata *metadata);

// Free memory allocated for track metadata
void MsrvTlFreeTrackMetadata(TrackMetadata *metadata);

// Load track metadata and extended properties from file
BindingResult MsrvTlLoadTrackMetadataExtended(const char *filepath,
                                              TrackMetadataExtended *metadata);

// Free memory allocated for extended track metadata, including the property
// arena. Safe to call on a partially initialized struct.
void MsrvTlFreeTrackMetadataExtended(TrackMetadataExtended *metadata);

// Extract cover art from file
BindingResult MsrvTlExtractCoverArt(const char *filepath, CoverArt *coverArt);

// Free memory allocated for cover art
void MsrvTlFreeCoverArt(CoverArt *coverArt);

#ifdef __cplusplus
}
#endif

#endif // TAGLIB_BINDINGS_H
