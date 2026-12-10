package schema

import "time"

type Track struct {
	LongID        string `json:"id"`
	ShortID       string `json:"short_id"`
	Name          string `json:"name"`
	Path          string `json:"path"` // path relative to the config DataPath
	Artist        string `json:"artist"`
	Album         string `json:"album"`
	TrackNum      int    `json:"track_num"`
	ThumbnailPath string `json:"thumbnail_path,omitempty"` // path relative to the config DataPath
}

type TrackExtended struct {
	Track
	FullPath   string            `json:"full_path"`
	Size       int64             `json:"size"`
	Accessed   time.Time         `json:"accessed"`
	Created    time.Time         `json:"created"`
	Modified   time.Time         `json:"modified"`
	Properties map[string]string `json:"properties"`
}

type Album struct {
	Name   string   `json:"name"`
	Tracks []string `json:"tracks"` // long IDs of all tracks
}
