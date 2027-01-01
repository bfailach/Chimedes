#include "model/ProjectFile.h"

#include "model/Scales.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <variant>
#include <vector>

namespace chimedes::model
{

namespace
{
    // -----------------------------------------------------------------------
    // Minimal JSON: just what this format needs, with no JUCE dependency (so the
    // engine and its tests still build on their own). Numbers are read and
    // written without depending on the system language (a decimal comma on a
    // Spanish Windows does not break the file).
    // -----------------------------------------------------------------------

    // Reads the number at `begin` and returns where it ends, or nullptr if there is
    // none or it does not fit in a double. The standard library Apple ships did not
    // have std::from_chars for doubles for years; there, a stream with the classic
    // locale does the same.
    const char* readDouble (const char* begin, const char* end, double& value)
    {
       #if defined (__cpp_lib_to_chars) && ! defined (CHIMEDES_NO_FROM_CHARS)
        const auto [next, error] = std::from_chars (begin, end, value);
        return error == std::errc() ? next : nullptr;
       #else
        const auto* next = begin;
        while (next != end && ((*next >= '0' && *next <= '9') || *next == '-' || *next == '+'
                               || *next == '.' || *next == 'e' || *next == 'E'))
            ++next;
        std::istringstream stream (std::string (begin, next));
        stream.imbue (std::locale::classic());
        stream >> value;
        return ! stream.fail() && stream.peek() == std::istringstream::traits_type::eof() ? next : nullptr;
       #endif
    }

    struct Json;
    using JsonArray = std::vector<Json>;
    using JsonObject = std::map<std::string, Json>;

    struct Json
    {
        std::variant<std::nullptr_t, bool, double, std::string,
                     std::shared_ptr<JsonArray>, std::shared_ptr<JsonObject>> value = nullptr;

        const JsonObject* object() const
        {
            const auto* p = std::get_if<std::shared_ptr<JsonObject>> (&value);
            return p != nullptr ? p->get() : nullptr;
        }

        const JsonArray* array() const
        {
            const auto* p = std::get_if<std::shared_ptr<JsonArray>> (&value);
            return p != nullptr ? p->get() : nullptr;
        }

        std::optional<double> number() const
        {
            if (const auto* d = std::get_if<double> (&value))
                return *d;
            return std::nullopt;
        }

        std::optional<bool> boolean() const
        {
            if (const auto* b = std::get_if<bool> (&value))
                return *b;
            return std::nullopt;
        }

        const std::string* string() const { return std::get_if<std::string> (&value); }
    };

    class Parser
    {
    public:
        explicit Parser (const std::string& textToParse) : text (textToParse) {}

        Json parseDocument()
        {
            auto result = parseValue (0);
            skipSpace();
            if (pos != text.size())
                fail ("unexpected text at the end");
            return result;
        }

    private:
        [[noreturn]] void fail (const std::string& what) const
        {
            // Line where the error is, for whoever edits the file by hand.
            const auto line = 1 + std::count (text.begin(), text.begin() + static_cast<std::ptrdiff_t> (std::min (pos, text.size())), '\n');
            throw std::runtime_error (what + " (line " + std::to_string (line) + ")");
        }

        void skipSpace()
        {
            while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\n' || text[pos] == '\r'))
                ++pos;
        }

        bool consume (char c)
        {
            skipSpace();
            if (pos < text.size() && text[pos] == c)
            {
                ++pos;
                return true;
            }
            return false;
        }

        void expect (char c)
        {
            if (! consume (c))
                fail (std::string ("expected '") + c + "'");
        }

        Json parseValue (int depth)
        {
            if (depth > 64)
                fail ("nesting too deep");

            skipSpace();
            if (pos >= text.size())
                fail ("the file ends too early");

            const auto c = text[pos];

            if (c == '{')  return parseObject (depth);
            if (c == '[')  return parseArray (depth);
            if (c == '"')  return { parseString() };
            if (c == 't' && text.compare (pos, 4, "true") == 0)   { pos += 4; return { true }; }
            if (c == 'f' && text.compare (pos, 5, "false") == 0)  { pos += 5; return { false }; }
            if (c == 'n' && text.compare (pos, 4, "null") == 0)   { pos += 4; return {}; }
            if (c == '-' || (c >= '0' && c <= '9'))               return { parseNumber() };

            fail ("invalid value");
        }

        Json parseObject (int depth)
        {
            expect ('{');
            auto object = std::make_shared<JsonObject>();

            if (! consume ('}'))
            {
                do
                {
                    skipSpace();
                    if (pos >= text.size() || text[pos] != '"')
                        fail ("expected a field name in quotes");
                    auto key = parseString();
                    expect (':');
                    (*object)[key] = parseValue (depth + 1);
                }
                while (consume (','));

                expect ('}');
            }

            return { object };
        }

        Json parseArray (int depth)
        {
            expect ('[');
            auto array = std::make_shared<JsonArray>();

            if (! consume (']'))
            {
                do
                    array->push_back (parseValue (depth + 1));
                while (consume (','));

                expect (']');
            }

            return { array };
        }

        double parseNumber()
        {
            const auto* begin = text.data() + pos;
            const auto* end = text.data() + text.size();
            double value = 0.0;
            const auto* next = readDouble (begin, end, value);
            if (next == nullptr || ! std::isfinite (value))
                fail ("invalid number");
            pos += static_cast<std::size_t> (next - begin);
            return value;
        }

        std::string parseString()
        {
            ++pos;  // opening quote
            std::string out;

            while (pos < text.size())
            {
                const auto c = text[pos++];

                if (c == '"')
                    return out;

                if (c != '\\')
                {
                    out += c;   // UTF-8 is copied as is
                    continue;
                }

                if (pos >= text.size())
                    break;

                const auto e = text[pos++];
                switch (e)
                {
                    case '"': case '\\': case '/': out += e; break;
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    case 'r': out += '\r'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'u':
                    {
                        auto code = parseHex4();

                        // Characters outside the basic plane (emoji, for example) come as
                        // two escapes. Half a pair is not a character: it becomes U+FFFD.
                        if (code >= 0xD800 && code < 0xDC00 && text.compare (pos, 2, "\\u") == 0)
                        {
                            const auto back = pos;
                            pos += 2;
                            const auto low = parseHex4();
                            if (low >= 0xDC00 && low < 0xE000)
                                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                            else
                                pos = back;
                        }
                        if (code >= 0xD800 && code < 0xE000)
                            code = 0xFFFD;

                        appendUtf8 (out, code);
                        break;
                    }
                    default: fail ("invalid escape in a string");
                }
            }

            fail ("missing closing quote of a string");
        }

        unsigned parseHex4()
        {
            if (pos + 4 > text.size())
                fail ("incomplete \\u escape");
            unsigned code = 0;
            const auto [p, err] = std::from_chars (text.data() + pos, text.data() + pos + 4, code, 16);
            if (err != std::errc() || p != text.data() + pos + 4)
                fail ("invalid \\u escape");
            pos += 4;
            return code;
        }

        static void appendUtf8 (std::string& out, unsigned code)
        {
            if (code < 0x80)
            {
                out += static_cast<char> (code);
            }
            else if (code < 0x800)
            {
                out += static_cast<char> (0xC0 | (code >> 6));
                out += static_cast<char> (0x80 | (code & 0x3F));
            }
            else if (code >= 0x10000)
            {
                out += static_cast<char> (0xF0 | (code >> 18));
                out += static_cast<char> (0x80 | ((code >> 12) & 0x3F));
                out += static_cast<char> (0x80 | ((code >> 6) & 0x3F));
                out += static_cast<char> (0x80 | (code & 0x3F));
            }
            else
            {
                out += static_cast<char> (0xE0 | (code >> 12));
                out += static_cast<char> (0x80 | ((code >> 6) & 0x3F));
                out += static_cast<char> (0x80 | (code & 0x3F));
            }
        }

        const std::string& text;
        std::size_t pos = 0;
    };

    // --- Writing --------------------------------------------------------------

    std::string number (double value)
    {
        if (! std::isfinite (value))
            value = 0.0;

        char buffer[64];
        const auto [end, error] = std::to_chars (buffer, buffer + sizeof (buffer), value);
        return error == std::errc() ? std::string (buffer, end) : "0";
    }

    std::string quoted (const std::string& s)
    {
        std::string out = "\"";
        for (const auto c : s)
        {
            switch (c)
            {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (static_cast<unsigned char> (c) < 0x20)
                    {
                        char hex[8];
                        std::snprintf (hex, sizeof (hex), "\\u%04x", static_cast<unsigned> (static_cast<unsigned char> (c)));
                        out += hex;
                    }
                    else
                    {
                        out += c;
                    }
            }
        }
        return out + "\"";
    }

    // Options as words: the file can be understood by reading it.
    template <typename Enum, std::size_t N>
    struct Names
    {
        std::array<std::pair<Enum, const char*>, N> items;

        const char* name (Enum value) const
        {
            for (const auto& [v, n] : items)
                if (v == value)
                    return n;
            return items[0].second;
        }

        Enum parse (const std::string* text, Enum fallback) const
        {
            if (text != nullptr)
                for (const auto& [v, n] : items)
                    if (*text == n)
                        return v;
            return fallback;
        }
    };

    const Names<PlaybackMode, 2> modeNames { { { { PlaybackMode::Timeline, "timeline" }, { PlaybackMode::Algorithm, "algorithm" } } } };
    const Names<TreeMethod, 4> treeNames { { { { TreeMethod::BFS, "bfs" }, { TreeMethod::DFS, "dfs" },
                                               { TreeMethod::Dijkstra, "dijkstra" }, { TreeMethod::Prim, "prim" } } } };
    const Names<Traversal, 2> traversalNames { { { { Traversal::BFS, "bfs" }, { Traversal::DFS, "dfs" } } } };
    const Names<SiblingMode, 2> siblingNames { { { { SiblingMode::Sequential, "sequential" }, { SiblingMode::Simultaneous, "simultaneous" } } } };

    // --- Reading with default values ------------------------------------------

    const Json* field (const JsonObject& object, const char* key)
    {
        const auto it = object.find (key);
        return it != object.end() ? &it->second : nullptr;
    }

    double numberOr (const JsonObject& object, const char* key, double fallback)
    {
        const auto* f = field (object, key);
        return f != nullptr && f->number() ? *f->number() : fallback;
    }

    bool boolOr (const JsonObject& object, const char* key, bool fallback)
    {
        const auto* f = field (object, key);
        return f != nullptr && f->boolean() ? *f->boolean() : fallback;
    }

    std::uint32_t idOr (const JsonObject& object, const char* key, std::uint32_t fallback)
    {
        const auto v = numberOr (object, key, -1.0);
        return v >= 0.0 && v <= 4.0e9 && v == std::floor (v) ? static_cast<std::uint32_t> (v) : fallback;
    }

    const std::string* stringOf (const JsonObject& object, const char* key)
    {
        const auto* f = field (object, key);
        return f != nullptr ? f->string() : nullptr;
    }

    Node readNode (const JsonObject& o)
    {
        Node n;
        n.id = idOr (o, "id", noNode);
        // A limit far beyond any real graph (10 000 beats), so the canvas and the
        // schedule never work with numbers that lose precision.
        n.x = std::clamp (numberOr (o, "x", 0.0), -1.0e6, 1.0e6);
        n.y = std::clamp (numberOr (o, "y", 0.0), -1.0e6, 1.0e6);
        n.durationBeats = std::clamp (numberOr (o, "duration", 1.0), 0.05, 64.0);
        n.velocity = static_cast<int> (std::clamp (std::round (numberOr (o, "velocity", 100.0)), 1.0, 127.0));
        n.instrument = idOr (o, "instrument", 0);

        if (const auto* f = field (o, "pitches"); f != nullptr && f->array() != nullptr)
            for (const auto& p : *f->array())
                if (const auto v = p.number())
                    n.pitches.push_back (static_cast<int> (std::clamp (std::round (*v), 0.0, 127.0)));

        std::sort (n.pitches.begin(), n.pitches.end());
        n.pitches.erase (std::unique (n.pitches.begin(), n.pitches.end()), n.pitches.end());
        if (n.pitches.empty())
            n.pitches = { 60 };

        return n;
    }

    // An unknown tonic or scale leaves the lock off: locking to another key would
    // change the music without saying so.
    KeyLock readKey (const JsonObject& o)
    {
        KeyLock key;
        bool knownRoot = false, knownScale = false;

        if (const auto* root = stringOf (o, "root"))
            for (int i = 0; i < 12; ++i)
                if (*root == rootName (i))
                {
                    key.root = i;
                    knownRoot = true;
                }

        if (const auto* scale = stringOf (o, "scale"))
            for (const auto& info : allScales())
                if (*scale == info.id)
                {
                    key.scale = info.scale;
                    knownScale = true;
                }

        key.enabled = knownRoot && knownScale && boolOr (o, "lock", false);
        return key;
    }

    Track readTrack (const JsonObject& o, TrackId fallbackId)
    {
        Track t;
        t.id = idOr (o, "id", fallbackId);
        if (const auto* name = stringOf (o, "name"))
            t.name = *name;
        t.directed = boolOr (o, "directed", true);
        t.mode = modeNames.parse (stringOf (o, "mode"), PlaybackMode::Timeline);
        t.treeMethod = treeNames.parse (stringOf (o, "treeMethod"), TreeMethod::BFS);
        t.traversal = traversalNames.parse (stringOf (o, "traversal"), Traversal::BFS);
        t.siblings = siblingNames.parse (stringOf (o, "siblings"), SiblingMode::Sequential);
        t.quantizeBeats = std::clamp (numberOr (o, "quantize", 0.0), 0.0, 16.0);
        t.instrument = idOr (o, "instrument", 1);
        t.muted = boolOr (o, "muted", false);
        t.soloed = boolOr (o, "solo", false);
        t.volumeDb = std::clamp (numberOr (o, "volume", 0.0), minVolumeDb, maxVolumeDb);
        t.pan = std::clamp (numberOr (o, "pan", 0.0), -1.0, 1.0);

        // Nodes: those without a valid id or with a repeated id get a new one.
        std::set<NodeId> used;
        if (const auto* f = field (o, "nodes"); f != nullptr && f->array() != nullptr)
            for (const auto& item : *f->array())
                if (const auto* obj = item.object())
                {
                    auto n = readNode (*obj);
                    if (n.id == noNode || used.count (n.id) > 0)
                        n.id = noNode;
                    else
                        used.insert (n.id);
                    t.nodes.push_back (std::move (n));
                }

        NodeId nextId = used.empty() ? 1 : *used.rbegin() + 1;
        for (auto& n : t.nodes)
            if (n.id == noNode)
                n.id = nextId++;

        std::unordered_set<NodeId> ids;
        for (const auto& n : t.nodes)
            ids.insert (n.id);
        const auto exists = [&ids] (NodeId id) { return ids.count (id) > 0; };

        // Edges: only between nodes that exist, with no loops or duplicates.
        std::set<std::pair<NodeId, NodeId>> seen;
        EdgeId nextEdge = 1;
        if (const auto* f = field (o, "edges"); f != nullptr && f->array() != nullptr)
            for (const auto& item : *f->array())
                if (const auto* obj = item.object())
                {
                    Edge e;
                    e.from = idOr (*obj, "from", noNode);
                    e.to = idOr (*obj, "to", noNode);
                    if (! exists (e.from) || ! exists (e.to) || e.from == e.to)
                        continue;

                    const auto key = t.directed ? std::make_pair (e.from, e.to)
                                                : std::make_pair (std::min (e.from, e.to), std::max (e.from, e.to));
                    if (! seen.insert (key).second)
                        continue;

                    e.id = nextEdge++;
                    t.edges.push_back (e);
                }

        const auto start = idOr (o, "start", noNode);
        const auto end = idOr (o, "end", noNode);
        t.startNode = exists (start) ? start : noNode;
        t.endNode = exists (end) ? end : noNode;

        return t;
    }
}

std::string projectToJson (const Project& project)
{
    std::string out;
    out += "{\n";
    out += "  \"format\": \"chimedes\",\n";
    out += "  \"version\": " + std::to_string (currentProjectFormatVersion) + ",\n";
    out += "  \"bpm\": " + number (project.bpm) + ",\n";

    // The key: only once it has been used, so other projects do not change.
    if (project.key != KeyLock{})
        out += "  \"key\": { \"lock\": " + std::string (project.key.enabled ? "true" : "false")
             + ", \"root\": " + quoted (rootName (project.key.root))
             + ", \"scale\": " + quoted (scaleInfo (project.key.scale).id) + " },\n";

    out += "  \"tracks\": [";

    for (std::size_t ti = 0; ti < project.tracks.size(); ++ti)
    {
        const auto& t = project.tracks[ti];
        out += ti == 0 ? "\n" : ",\n";
        out += "    {\n";
        out += "      \"id\": " + std::to_string (t.id) + ",\n";
        out += "      \"name\": " + quoted (t.name) + ",\n";
        out += "      \"directed\": " + std::string (t.directed ? "true" : "false") + ",\n";
        out += "      \"mode\": " + quoted (modeNames.name (t.mode)) + ",\n";
        out += "      \"treeMethod\": " + quoted (treeNames.name (t.treeMethod)) + ",\n";
        out += "      \"traversal\": " + quoted (traversalNames.name (t.traversal)) + ",\n";
        out += "      \"siblings\": " + quoted (siblingNames.name (t.siblings)) + ",\n";
        out += "      \"quantize\": " + number (t.quantizeBeats) + ",\n";
        out += "      \"instrument\": " + std::to_string (t.instrument) + ",\n";
        out += "      \"muted\": " + std::string (t.muted ? "true" : "false") + ",\n";
        out += "      \"solo\": " + std::string (t.soloed ? "true" : "false") + ",\n";
        out += "      \"volume\": " + number (t.volumeDb) + ",\n";
        out += "      \"pan\": " + number (t.pan) + ",\n";
        out += "      \"start\": " + std::to_string (t.startNode) + ",\n";
        out += "      \"end\": " + std::to_string (t.endNode) + ",\n";

        // One node and one edge per line: the file stays easy to read and to diff.
        out += "      \"nodes\": [";
        for (std::size_t i = 0; i < t.nodes.size(); ++i)
        {
            const auto& n = t.nodes[i];
            std::string pitches;
            for (std::size_t p = 0; p < n.pitches.size(); ++p)
                pitches += (p == 0 ? "" : ", ") + std::to_string (n.pitches[p]);

            out += i == 0 ? "\n" : ",\n";
            out += "        { \"id\": " + std::to_string (n.id)
                 + ", \"x\": " + number (n.x)
                 + ", \"y\": " + number (n.y)
                 + ", \"pitches\": [" + pitches + "]"
                 + ", \"duration\": " + number (n.durationBeats)
                 + ", \"velocity\": " + std::to_string (n.velocity)
                 + ", \"instrument\": " + std::to_string (n.instrument) + " }";
        }
        out += t.nodes.empty() ? "],\n" : "\n      ],\n";

        out += "      \"edges\": [";
        for (std::size_t i = 0; i < t.edges.size(); ++i)
        {
            const auto& e = t.edges[i];
            out += i == 0 ? "\n" : ",\n";
            out += "        { \"id\": " + std::to_string (e.id)
                 + ", \"from\": " + std::to_string (e.from)
                 + ", \"to\": " + std::to_string (e.to) + " }";
        }
        out += t.edges.empty() ? "]\n" : "\n      ]\n";
        out += "    }";
    }

    out += project.tracks.empty() ? "]" : "\n  ]";

    // Samples: only if there are any, so projects without samples do not change.
    if (! project.samples.empty())
    {
        out += ",\n  \"samples\": [";
        for (std::size_t i = 0; i < project.samples.size(); ++i)
        {
            const auto& smp = project.samples[i];
            out += i == 0 ? "\n" : ",\n";
            out += "    { \"id\": " + std::to_string (smp.id)
                 + ", \"name\": " + quoted (smp.name)
                 + ", \"path\": " + quoted (smp.path)
                 + ", \"root\": " + std::to_string (smp.rootNote) + " }";
        }
        out += "\n  ]";
    }

    out += "\n}\n";
    return out;
}

ProjectLoadResult projectFromJson (const std::string& json)
{
    ProjectLoadResult result;

    Json root;
    try
    {
        root = Parser (json).parseDocument();
    }
    catch (const std::exception& e)
    {
        result.error = std::string ("The file is damaged: ") + e.what() + ".";
        return result;
    }

    const auto* object = root.object();
    const auto* format = object != nullptr ? stringOf (*object, "format") : nullptr;
    if (format == nullptr || *format != "chimedes")
    {
        result.error = "This is not a Chimedes project.";
        return result;
    }

    const auto version = numberOr (*object, "version", 1.0);
    if (version > currentProjectFormatVersion)
    {
        result.error = "The project was made with a newer version of Chimedes.";
        return result;
    }

    result.project.formatVersion = currentProjectFormatVersion;
    result.project.bpm = std::clamp (numberOr (*object, "bpm", 120.0), 20.0, 400.0);

    if (const auto* f = field (*object, "key"); f != nullptr && f->object() != nullptr)
        result.project.key = readKey (*f->object());

    if (const auto* f = field (*object, "tracks"); f != nullptr && f->array() != nullptr)
    {
        if (f->array()->size() > maxTracks)
        {
            result.error = "The project has " + std::to_string (f->array()->size()) + " tracks; the most Chimedes can play is "
                         + std::to_string (maxTracks) + ".";
            return result;
        }

        TrackId nextTrack = 1;
        for (const auto& item : *f->array())
            if (const auto* obj = item.object())
                result.project.tracks.push_back (readTrack (*obj, nextTrack++));

        // Track ids: a missing (0) or repeated one gets a new number.
        std::set<TrackId> usedTracks;
        for (auto& t : result.project.tracks)
        {
            while (t.id == 0 || usedTracks.count (t.id) > 0)
                t.id = nextTrack++;
            usedTracks.insert (t.id);
        }
    }

    // Samples: id between 7 and 16, not repeated and with a path; the rest are dropped.
    if (const auto* f = field (*object, "samples"); f != nullptr && f->array() != nullptr)
        for (const auto& item : *f->array())
            if (const auto* obj = item.object())
            {
                Sample smp;
                smp.id = idOr (*obj, "id", 0);
                if (const auto* path = stringOf (*obj, "path"))
                    smp.path = *path;
                if (const auto* name = stringOf (*obj, "name"))
                    smp.name = *name;
                smp.rootNote = static_cast<int> (std::clamp (std::round (numberOr (*obj, "root", 60.0)), 0.0, 127.0));

                const bool duplicate = std::any_of (result.project.samples.begin(), result.project.samples.end(),
                                                    [&smp] (const Sample& other) { return other.id == smp.id; });
                if (smp.id >= 7 && smp.id <= 16 && ! smp.path.empty() && ! duplicate)
                    result.project.samples.push_back (std::move (smp));
            }

    if (result.project.tracks.empty())
    {
        Track empty;
        empty.id = 1;
        result.project.tracks.push_back (std::move (empty));
    }

    result.ok = true;
    return result;
}

} // namespace chimedes::model
