import { type ReactNode, useContext, useEffect, useState } from "react";

import { AppContext } from "src/AppState";
import { getTrackCover } from "src/Track";
import type { TrackExtended } from "src/TrackData";
import { fetchAPI } from "src/apiServer";

import "./CurrentTrackTab.css";

function formatSize(bytes: number): string {
  const units = ["B", "KiB", "MiB", "GiB", "TiB"];
  let value = bytes;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) {
    value /= 1024;
    unit++;
  }
  const human =
    unit === 0 ? `${value} B` : `${value.toFixed(1)} ${units[unit]}`;
  return `${human} (${bytes.toLocaleString("en-US")} bytes)`;
}

function formatDate(value: string): string {
  const date = new Date(value);
  if (isNaN(date.getTime())) return value;
  return date.toLocaleString();
}

function formatDuration(value: string): string {
  const seconds = Number(value);
  if (!Number.isFinite(seconds)) return value;

  const total = Math.max(0, Math.floor(seconds));
  const hours = Math.floor(total / 3600);
  const minutes = Math.floor((total % 3600) / 60);
  const secs = total % 60;
  const paddedSecs = secs.toString().padStart(2, "0");

  if (hours > 0) {
    return `${hours}:${minutes.toString().padStart(2, "0")}:${paddedSecs}`;
  }
  return `${minutes}:${paddedSecs}`;
}

function formatSampleRate(value: string): string {
  const hz = Number(value);
  if (!Number.isFinite(hz)) return value;
  return `${hz.toLocaleString("en-US")} Hz`;
}

function humanizePropertyKey(key: string): string {
  return key
    .toLowerCase()
    .replace(/_/g, " ")
    .replace(/\b\w/g, (c) => c.toUpperCase());
}

const AUDIO_PROPERTIES = [
  { key: "AUDIO_LENGTH", label: "Length", format: formatDuration },
  {
    key: "AUDIO_BITRATE",
    label: "Bitrate",
    format: (value: string) => `${value} kbps`,
  },
  {
    key: "AUDIO_SAMPLE_RATE",
    label: "Sample rate",
    format: formatSampleRate,
  },
  { key: "AUDIO_CHANNELS", label: "Channels", format: (value: string) => value },
];

const PROPERTY_LABELS: Record<string, string> = {
  ALBUMARTIST: "Album artist",
  DATE: "Date",
  YEAR: "Year",
  GENRE: "Genre",
  COMMENT: "Comment",
  TRACKNUMBER: "Track number",
  TRACKTOTAL: "Total tracks",
  TOTALTRACKS: "Total tracks",
  DISCNUMBER: "Disc number",
  DISCTOTAL: "Total discs",
  TOTALDISCS: "Total discs",
  COMPOSER: "Composer",
  CONDUCTOR: "Conductor",
  LYRICIST: "Lyricist",
  ARRANGER: "Arranger",
  BPM: "BPM",
  ISRC: "ISRC",
  LABEL: "Label",
  PUBLISHER: "Publisher",
  COPYRIGHT: "Copyright",
  ENCODEDBY: "Encoded by",
  ENCODING: "Encoding",
  GROUPING: "Grouping",
  MOOD: "Mood",
  MEDIA: "Media",
  CATALOGNUMBER: "Catalog number",
  REPLAYGAIN_TRACK_GAIN: "ReplayGain track gain",
  REPLAYGAIN_TRACK_PEAK: "ReplayGain track peak",
  REPLAYGAIN_ALBUM_GAIN: "ReplayGain album gain",
  REPLAYGAIN_ALBUM_PEAK: "ReplayGain album peak",
};

const PROPERTY_ORDER = [
  "GENRE",
  "DATE",
  "YEAR",
  "TRACKNUMBER",
  "TRACKTOTAL",
  "TOTALTRACKS",
  "DISCNUMBER",
  "DISCTOTAL",
  "TOTALDISCS",
  "ALBUMARTIST",
  "COMPOSER",
  "CONDUCTOR",
  "LYRICIST",
  "ARRANGER",
  "BPM",
  "ISRC",
  "LABEL",
  "PUBLISHER",
  "COPYRIGHT",
  "ENCODEDBY",
  "ENCODING",
  "COMMENT",
  "GROUPING",
  "MOOD",
  "MEDIA",
  "CATALOGNUMBER",
  "REPLAYGAIN_TRACK_GAIN",
  "REPLAYGAIN_TRACK_PEAK",
  "REPLAYGAIN_ALBUM_GAIN",
  "REPLAYGAIN_ALBUM_PEAK",
];

const IGNORED_PROPERTIES = new Set([
  "TITLE",
  "ARTIST",
  "ALBUM",
  "LYRICS",
  "UNSYNCEDLYRICS",
  "SYNCEDLYRICS",
  "SUBTITLE",
  "SUBTITLES",
  "DISCSUBTITLE",
  "PICTURE",
  "COVERART",
  "METADATA_BLOCK_PICTURE",
]);

function InfoRow({
  label,
  children,
}: {
  label: string;
  children: ReactNode;
}) {
  return (
    <tr>
      <th>{label}</th>
      <td>{children}</td>
    </tr>
  );
}

function SeparatorRow() {
  return (
    <tr className="current-track-separator">
      <td colSpan={2}>
        <hr />
      </td>
    </tr>
  );
}

export function CurrentTrackTab() {
  const c = useContext(AppContext)!;
  const track = c.as.currentTrack;
  const [extended, setExtended] = useState<TrackExtended | null>(null);
  const [error, setError] = useState<{ id: string; message: string } | null>(
    null,
  );

  useEffect(() => {
    if (!track) {
      setExtended(null);
      setError(null);
      return;
    }

    let ignored = false;
    setExtended(null);
    setError(null);
    fetchAPI(`/track/${track.id}/info`)
      .then((data: TrackExtended) => {
        if (!ignored) setExtended(data);
      })
      .catch((e) => {
        if (!ignored) setError({ id: track.id, message: e.toString() });
      });

    return () => {
      ignored = true;
    };
  }, [track]);

  if (!track) {
    return (
      <div className="current-track-tab">
        <div className="current-track-empty">No track playing</div>
      </div>
    );
  }

  const info = extended?.id === track.id ? extended : null;
  const currentError = error?.id === track.id ? error.message : null;
  const pending = info === null && currentError === null;
  const unavailable = pending ? "Loading..." : "Unavailable";

  const properties = info?.properties ?? {};
  const audioProperties = AUDIO_PROPERTIES.filter(
    ({ key }) => properties[key] !== undefined && properties[key] !== "",
  ).map(({ key, label, format }) => ({
    key,
    label,
    value: format(properties[key]),
  }));
  const basicProperties = Object.entries(properties)
    .filter(
      ([key, value]) =>
        value !== "" &&
        !key.startsWith("AUDIO_") &&
        !IGNORED_PROPERTIES.has(key),
    )
    .sort(([a], [b]) => {
      const aIndex = PROPERTY_ORDER.indexOf(a);
      const bIndex = PROPERTY_ORDER.indexOf(b);
      if (aIndex !== -1 || bIndex !== -1) {
        if (aIndex === -1) return 1;
        if (bIndex === -1) return -1;
        return aIndex - bIndex;
      }
      return a.localeCompare(b);
    })
    .map(([key, value]) => ({
      key,
      label: PROPERTY_LABELS[key] ?? humanizePropertyKey(key),
      value,
    }));

  const handleSearch = (query: string) => {
    c.interactiveSetSearchQuery(query);
    c.setLeftTab("tracks");
  };

  return (
    <div className="current-track-tab">
      <div className="current-track-header">
        {(track.album !== "" || track.artist !== "") && (
          <div className="current-track-album-artist">
            {track.album}
            {track.album !== "" && track.artist !== "" && " — "}
            {track.artist}
          </div>
        )}
        <img
          className="current-track-cover"
          src={getTrackCover(track)}
          alt=""
        />
        <div className="current-track-title">{track.name}</div>
      </div>
      <table className="current-track-table">
        <tbody>
          <InfoRow label="Full path">
            {info ? info.full_path : unavailable}
          </InfoRow>
          <InfoRow label="Size">
            {info ? formatSize(info.size) : unavailable}
          </InfoRow>
          <InfoRow label="ID">
            {track.id} ({track.short_id})
          </InfoRow>
          <SeparatorRow />
          <InfoRow label="Accessed">
            {info ? formatDate(info.accessed) : unavailable}
          </InfoRow>
          <InfoRow label="Created">
            {info ? formatDate(info.created) : unavailable}
          </InfoRow>
          <InfoRow label="Modified">
            {info ? formatDate(info.modified) : unavailable}
          </InfoRow>
          <SeparatorRow />
          <InfoRow label="Name">{track.name}</InfoRow>
          <InfoRow label="Artist">
            {track.artist !== "" ? (
              <a
                className="current-track-search"
                href="#"
                onClick={(e) => {
                  e.preventDefault();
                  handleSearch(`artist:"${track.artist}"`);
                }}
              >
                {track.artist}
              </a>
            ) : (
              track.artist
            )}
          </InfoRow>
          <InfoRow label="Album">
            {track.album !== "" ? (
              <a
                className="current-track-search"
                href="#"
                onClick={(e) => {
                  e.preventDefault();
                  handleSearch(`album:"${track.album}"`);
                }}
              >
                {track.album}
              </a>
            ) : (
              track.album
            )}
          </InfoRow>
          {audioProperties.length > 0 && (
            <>
              <SeparatorRow />
              {audioProperties.map(({ key, label, value }) => (
                <InfoRow key={key} label={label}>
                  {value}
                </InfoRow>
              ))}
            </>
          )}
          {basicProperties.length > 0 && (
            <>
              <SeparatorRow />
              {basicProperties.map(({ key, label, value }) => (
                <InfoRow key={key} label={label}>
                  {value}
                </InfoRow>
              ))}
            </>
          )}
        </tbody>
      </table>
    </div>
  );
}
