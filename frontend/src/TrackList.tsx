import { faMinus, faShuffle } from "@fortawesome/free-solid-svg-icons";
import { FontAwesomeIcon } from "@fortawesome/react-fontawesome";
import {
  type RefObject,
  useCallback,
  useContext,
  useEffect,
  useRef,
  useState,
} from "react";

import { AppContext } from "src/AppState";
import { Track } from "src/Track";
import { type TrackData } from "src/TrackData";
import type { TrackQueueStateType } from "src/TrackQueue";
import { shuffled } from "src/utils";

import "./TrackList.css";

const PAGE_SIZE = 50;
const TRACK_HEIGHT_PX = 72;

export type TrackListProps = {
  tracks: TrackData[];
  parentElement: RefObject<HTMLElement | null>;
  targetQueue?: TrackQueueStateType; // "full" means enqueue, "queued" means unqueue
};

export function TrackList(props: TrackListProps) {
  const { tracks, parentElement } = props;
  const c = useContext(AppContext)!;

  const listRef = useRef<HTMLDivElement>(null);
  const trackRefs = useRef<(HTMLDivElement | null)[]>([]);

  // Scrolling functions

  const [trackScrolled, scrollToTrack] = useState(-1);
  const trackScrollChanged = useRef(false);

  useEffect(() => {
    if (trackScrolled < 0) return;
    if (trackScrolled > displayedCount) {
      setDisplayedCount(trackScrolled + PAGE_SIZE);
      trackScrollChanged.current = true; // delay scrollIntoView until next render
    } else {
      trackRefs.current[trackScrolled]?.scrollIntoView({ block: "nearest" });
    }
  }, [trackScrolled]);

  useEffect(() => {
    if (trackScrollChanged.current && trackRefs.current[trackScrolled]) {
      trackScrollChanged.current = false;
      trackRefs.current[trackScrolled]?.scrollIntoView({ block: "nearest" });
    }
  }, [trackScrollChanged.current, trackRefs.current[trackScrolled]]);

  useEffect(() => {
    // Only scroll the queue
    if (
      props.targetQueue === "queued" &&
      c.queue.trackNavigated &&
      c.queue.trackState.index !== null
    ) {
      scrollToTrack(c.queue.trackState.index);
      c.queue.setTrackNavigated(false);
    }
  }, [props.targetQueue === "queued" && c.queue.trackNavigated]);

  // Displayed count

  const [displayedCount, setDisplayedCount] = useState(
    trackScrolled + PAGE_SIZE,
  );

  useEffect(() => {
    setDisplayedCount(PAGE_SIZE);
  }, [tracks.length]);

  const displayedTracks = tracks.slice(0, displayedCount);

  // Scroll event decreasing setDisplayedCount for scrolling up

  const lastScrollTop = useRef(0);

  useEffect(() => {
    const pe = parentElement.current;
    if (!pe) return;

    const handleScroll = () => {
      const scrollTop = pe.scrollTop;
      if (scrollTop < lastScrollTop.current) {
        const visibleStart = Math.floor(scrollTop / TRACK_HEIGHT_PX);
        setDisplayedCount(
          Math.max(visibleStart + PAGE_SIZE, trackScrolled + PAGE_SIZE),
        );
      }
      lastScrollTop.current = scrollTop;
    };

    pe.addEventListener("scroll", handleScroll);
    return () => pe.removeEventListener("scroll", handleScroll);
  }, [parentElement.current, trackScrolled]);

  // Sentinel for scrolling down

  const sentinelRef = useRef<HTMLDivElement>(null);
  const hasMore = displayedCount < tracks.length;

  const loadMore = useCallback(() => {
    if (hasMore) {
      setDisplayedCount((prev) => Math.min(prev + PAGE_SIZE, tracks.length));
    }
  }, [hasMore, tracks.length]);

  useEffect(() => {
    const sentinel = sentinelRef.current;
    if (!sentinel) return;

    const observer = new IntersectionObserver(
      (entries) => {
        if (entries[0].isIntersecting) {
          loadMore();
        }
      },
      { rootMargin: `${TRACK_HEIGHT_PX * 2}px` },
    );

    observer.observe(sentinel);
    return () => observer.disconnect();
  }, [loadMore]);

  return (
    <div className="track-list" ref={listRef}>
      {props.targetQueue === "queued" && (
        <div className="track-list-buttons">
          <button className="btn" onClick={() => c.queue.remove()}>
            <FontAwesomeIcon icon={faMinus} />
            Remove all from queue
          </button>
          <button
            className="btn"
            onClick={() =>
              c.queue.setTrackState({ type: "queued", data: shuffled(tracks), index: null })
            }
          >
            <FontAwesomeIcon icon={faShuffle} />
            Shuffle queue
          </button>
        </div>
      )}

      {displayedTracks.map((track, index) => (
        <div
          key={props.targetQueue === "queued" ? `${index}-${track.id}` : track.id}
          ref={(el) => {
            trackRefs.current[index] = el;
          }}
        >
          <Track
            track={track}
            position={
              props.targetQueue !== undefined
                ? { type: props.targetQueue, index }
                : undefined
            }
          />
        </div>
      ))}

      {hasMore && <div ref={sentinelRef} style={{ height: "1px" }} />}
    </div>
  );
}
