module;
#include <vector>
#include <filesystem>
#include <cstdint>

export module Asset.Sequence;

import Core.ArtifactString;


// ================================================================
// M-AB-2 Asset Browser Sequence Grouping — Phase 1: Detection Core
// ================================================================
// Design goals:
//   • Detect image sequence groups (foo_0001.png … foo_0100.png)
//   • Zero false-positives: only consecutive integer-padded runs
//   • Filesystem-agnostic: works on a flat list of filenames
//   • No Qt dependency — pure std, usable from ArtifactCore
// ================================================================

export namespace ArtifactCore {

// ----------------------------------------------------------------
// FrameToken — the decomposed parts of a sequenced filename
// ----------------------------------------------------------------
struct FrameToken {
    String prefix;            // "image_"   "shotA."   "render-v003-"
    int64_t     frame   = 0;  // 1, 42, 1001
    int         padding = 0;  // zero-padding width (4 → "0001")
    String suffix;            // ".png"  ".exr"  ".tif"
};

// ----------------------------------------------------------------
// SequenceGroup — one logical image sequence
// ----------------------------------------------------------------
struct SequenceGroup {
    String prefix;                // common prefix
    String suffix;                // common extension
    int         padding = 0;      // detected zero-padding
    int64_t     firstFrame = 0;
    int64_t     lastFrame  = 0;
    std::vector<String> filenames;       // sorted, all members

    /// Frame numbers absent between firstFrame and lastFrame.
    /// Populated only when detection ran with MissingFramePolicy::Preserve.
    std::vector<int64_t> missingFrames;

    /// Display name: e.g.  "image_[0001-0100].png  (100 frames)"
    String displayName() const;

    /// Returns the representative filename (first frame).
    String representative() const
    {
        return filenames.front();
    }

    /// Returns the printf-style path pattern, e.g.  "image_%04lld.png"
    String pathPattern() const;
};

// ----------------------------------------------------------------
// Result from detectSequences()
// ----------------------------------------------------------------
struct SequenceDetectionResult {
    std::vector<SequenceGroup>  sequences;   // found groups (≥2 frames)
    std::vector<String>         singles;     // files that aren't in any group
};

// ----------------------------------------------------------------
// MissingFramePolicy — how gaps between detected frame numbers are
// reported.
//
//   Split    (default) : a gap ends the current run; each consecutive
//                        run becomes its own SequenceGroup.  Groups
//                        never contain missing frames.
//   Preserve           : the whole bucket stays one SequenceGroup and
//                        absent frame numbers are reported through
//                        SequenceGroup::missingFrames.
// ----------------------------------------------------------------
enum class MissingFramePolicy : std::uint8_t {
    Split,
    Preserve
};

// ----------------------------------------------------------------
// detectSequences()
//
// @param filenames    Flat list of filenames (basenames only,
//                     NOT full paths — the caller prepends the dir).
// @param minFrames    Minimum number of frames to form a sequence (default 2).
// @param policy       Gap handling; see MissingFramePolicy.
//
// Filenames that look like "image_0001.png" are grouped by
// (prefix, suffix, padding).  Groups with fewer than minFrames
// files are demoted back to singles.
// ----------------------------------------------------------------
SequenceDetectionResult detectSequences(
    const std::vector<String>& filenames,
    int minFrames = 2,
    MissingFramePolicy policy = MissingFramePolicy::Split);

// ----------------------------------------------------------------
// detectSequencesInDirectory()
//
// Convenience wrapper that reads a directory listing (sorted by name)
// and runs detectSequences().  Returns the same SequenceDetectionResult.
// The caller can prepend the directory path to each filename to get
// full paths.
//
// Only regular files are considered; subdirectories are skipped.
// ----------------------------------------------------------------
SequenceDetectionResult detectSequencesInDirectory(
    const std::filesystem::path& dir,
    int minFrames = 2);

} // namespace ArtifactCore
