import * as z from "zod";

export const TrackDataSchema = z.object({
  id: z.string(),
  short_id: z.string(),
  name: z.string(),
  artist: z.string(),
  album: z.string(),
  path: z.string(),
  thumbnail_path: z.string().optional(),
});

export type TrackData = z.infer<typeof TrackDataSchema>;

export const TrackExtendedSchema = TrackDataSchema.extend({
  full_path: z.string(),
  size: z.number(),
  accessed: z.string(),
  created: z.string(),
  modified: z.string(),
  properties: z.record(z.string(), z.string()).default({}),
});

export type TrackExtended = z.infer<typeof TrackExtendedSchema>;

export interface TrackListResult {
  filters: Record<string, string>;
  limit: number;
  tracks: TrackData[];
}
