module;

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

module Asset.Sequence;

import Utils.Optional;
import Container.NamedVector;
import Container.Debug;

namespace ArtifactCore {
namespace {

Optional<FrameToken> parseFrameToken(const String& filename)
{
    // Pattern: (anything)(one-or-more-digits)(\.[a-zA-Z0-9]+)$
    // Hand-scanned equivalent of the former
    //   ^(.*?)(\d+)(\.[a-zA-Z0-9]+)$
    // regex: the suffix dot must be the last dot (the extension cannot
    // contain a dot), the digit run must end exactly at that dot, and
    // everything before the digit run is the prefix.
    const char* const text = filename.data();
    const std::size_t length = filename.length();

    std::size_t dot = length;
    while (dot > 0 && text[dot - 1] != '.') --dot;
    if (dot == 0) return {};            // no dot at all
    --dot;                              // index of the last '.'
    if (dot + 1 >= length) return {};   // empty extension
    for (std::size_t i = dot + 1; i < length; ++i) {
        const char c = text[i];
        const bool alnum = (c >= '0' && c <= '9') ||
                           (c >= 'a' && c <= 'z') ||
                           (c >= 'A' && c <= 'Z');
        if (!alnum) return {};
    }

    std::size_t digitsBegin = dot;
    while (digitsBegin > 0 && text[digitsBegin - 1] >= '0' &&
           text[digitsBegin - 1] <= '9') {
        --digitsBegin;
    }
    const std::size_t digitCount = dot - digitsBegin;
    if (digitCount == 0 || digitCount > 18) return {};

    FrameToken tok;
    tok.frame = 0;
    for (std::size_t i = digitsBegin; i < dot; ++i) {
        tok.frame = tok.frame * 10 + (text[i] - '0');
    }
    tok.prefix  = String(text, digitsBegin);
    tok.suffix  = String(text + dot, length - dot);
    tok.padding = static_cast<int>(digitCount);
    return tok;
}

// Group key = (prefix, suffix, padding)
struct GroupKey {
    std::string prefix;
    std::string suffix;
    int         padding;
    bool operator<(const GroupKey& o) const noexcept
    {
        if (prefix != o.prefix) return prefix < o.prefix;
        if (suffix != o.suffix) return suffix < o.suffix;
        return padding < o.padding;
    }
};

} // namespace

String SequenceGroup::displayName() const
{
    char buf[512];
    std::snprintf(buf, sizeof(buf),
        "%s[%0*lld-%0*lld]%s  (%zu frames)",
        toStdString(prefix).c_str(),
        padding, (long long)firstFrame,
        padding, (long long)lastFrame,
        toStdString(suffix).c_str(),
        filenames.size());
    return String(buf);
}

String SequenceGroup::pathPattern() const
{
    char widthSpec[16];
    std::snprintf(widthSpec, sizeof(widthSpec), "%%0%dlld", padding);
    return String(toStdString(prefix) + widthSpec + toStdString(suffix));
}

SequenceDetectionResult detectSequences(
    const std::vector<String>& filenames,
    int minFrames,
    MissingFramePolicy policy)
{
    minFrames = std::max(2, minFrames);

    // Map from GroupKey → [(frame, filename)]
    std::map<GroupKey, std::vector<std::pair<int64_t, std::string>>> buckets;
    NamedVector<std::string> unparsed{
        makeNamedVector<std::string>(ContainerName{"AssetSequenceUnparsedNames"})};

    for (const auto& fn : filenames) {
        auto tok = parseFrameToken(fn);
        if (!tok) {
            unparsed.append(toStdString(fn));
            continue;
        }
        GroupKey key{toStdString(tok->prefix), toStdString(tok->suffix), tok->padding};
        buckets[key].emplace_back(tok->frame, toStdString(fn));
    }

    SequenceDetectionResult result;

    for (auto& [key, frames] : buckets) {
        // Sort by frame number
        std::sort(frames.begin(), frames.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });

        if (static_cast<int>(frames.size()) < minFrames) {
            // Too few frames — treat as singles
            for (const auto& [frame, fn] : frames) {
                result.singles.emplace_back(fn);
            }
            continue;
        }

        // Preserve keeps the whole bucket as one group and reports the
        // absent frame numbers instead of splitting the run.
        if (policy == MissingFramePolicy::Preserve) {
            SequenceGroup grp;
            grp.prefix     = String(key.prefix);
            grp.suffix     = String(key.suffix);
            grp.padding    = key.padding;
            grp.firstFrame = frames.front().first;
            grp.lastFrame  = frames.back().first;
            grp.filenames.reserve(frames.size());
            int64_t expectedFrame = grp.firstFrame;
            for (const auto& [frame, fn] : frames) {
                while (expectedFrame < frame) {
                    grp.missingFrames.emplace_back(expectedFrame++);
                }
                expectedFrame = frame + 1;
                grp.filenames.emplace_back(fn);
            }
            result.sequences.push_back(std::move(grp));
            continue;
        }

        // Split on gaps so each reported group is a truly consecutive run.
        // This keeps the sequence contract deterministic for importers and
        // avoids presenting missing frames as available media.
        NamedVector<std::pair<int64_t, std::string>> run{
            makeNamedVector<std::pair<int64_t, std::string>>(ContainerName{"AssetSequenceFrameRun"})};
        run.reserve(frames.size());

        const auto flushRun = [&]() {
            if (static_cast<int>(run.size()) < minFrames) {
                for (const auto& [frame, fn] : run) {
                    result.singles.emplace_back(fn);
                }
                    run.clear();
                return;
            }

            SequenceGroup grp;
            grp.prefix     = String(key.prefix);
            grp.suffix     = String(key.suffix);
            grp.padding    = key.padding;
            grp.firstFrame = run.first()->first;
            grp.lastFrame  = run.last()->first;
            grp.filenames.reserve(run.size());
            for (const auto& [frame, fn] : run) {
                grp.filenames.emplace_back(fn);
            }
            result.sequences.push_back(std::move(grp));
            run.clear();
        };

        for (const auto& frame : frames) {
            if (!run.empty() && frame.first != run.last()->first + 1) {
                flushRun();
            }
            run.append(frame);
        }
        flushRun();
    }

    // Merge unparsed into singles
    for (auto& fn : unparsed) {
        result.singles.emplace_back(fn);
    }

    return result;
}

SequenceDetectionResult detectSequencesInDirectory(
    const std::filesystem::path& dir,
    int minFrames)
{
    NamedVector<std::string> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file()) continue;
        names.push_back(entry.path().filename().string());
    }
    std::sort(names.begin(), names.end());
    NamedVector<String> coreNames;
    coreNames.reserve(names.size());
    for (const auto& name : names) {
        coreNames.emplace_back(name);
    }
    return detectSequences(coreNames.toStdVector(), minFrames);
}

} // namespace ArtifactCore
