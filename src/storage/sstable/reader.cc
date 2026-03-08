#include "reader.hh"
#include "writer.hh"  // for MAGIC constant
#include <stdexcept>

namespace scylla {

SSTableReader::SSTableReader(const std::string &path) : _path(path) {
    _file.open(path, std::ios::in | std::ios::binary);
    if (!_file.is_open()) {
        throw std::runtime_error("Failed to open SSTable: " + path);
    }

    // read footer (last 16 bytes): [index_offset:8][entry_count:4][MAGIC:4]
    _file.seekg(-16, std::ios::end);
    _index_offset = read_uint64();
    _entry_count = read_uint32();
    uint32_t magic = read_uint32();

    // verify magic number
    if (magic != SSTableWriter::MAGIC) {
        throw std::runtime_error("Invalid SSTable magic number: " + path);
    }

    // load index into memory
    load_index();
}

void SSTableReader::load_index() {
    // seek to _index_offset
    _file.seekg(_index_offset, std::ios::beg);
    _index.clear();
    // read entry_count index entries
    // each entry: [key_length][key][offset:8]
    for (size_t i = 0; i < _entry_count; i++) {
        IndexEntry entry;
        entry.key = read_string();
        entry.offset = read_uint64();
        _index.push_back(std::move(entry));
        // here we can code: _index.emplace_back(read_string(), read_uint64()); for remove temporary variable entry
    }
}

std::optional<Cell> SSTableReader::get(const std::string &key) {
    // binary search in index to find the key
    size_t left = 0, right = _index.size();
    while (left < right) {
        size_t mid = left + (right - left) / 2;
        if (_index[mid].key == key) {
            // found - seek to offset and read cell
            _file.seekg(_index[mid].offset, std::ios::beg);
            read_string(); // skip key
            return read_cell();
        } else if (_index[mid].key < key) {
            left = mid + 1;
        } else {
            right = mid;
        }
    }
    return std::nullopt; // key not found
}

void SSTableReader::scan(const std::function<bool(const std::string &, const Cell &)>& callback) {
    // seek to beginning of data section (offset 0)
    _file.seekg(0, std::ios::beg);
    // read all entries until index_offset, calling callback for each
    for (size_t i = 0; i < _entry_count; i++) {
        std::string key = read_string();
        Cell cell = read_cell();
        if (!callback(key, cell)) {
            break; // stop iteration if callback returns false
        }
    }
}

void SSTableReader::scan(const std::string &start_key,
    const std::string &end_key,
    const std::function<bool(const std::string &, const Cell &)>& callback) {
    // find starting index using bin search
    size_t start_idx = 0;
    if (!start_key.empty()) {
        size_t left = 0, right = _index.size();
        while (left < right) {
            size_t mid = left + (right - left) / 2;
            if (_index[mid].key < start_key) {
                left = mid + 1;
            } else {
                right = mid;
            }
        }
        start_idx = left;
    }

    // iterate from start_idx
    for (size_t i = start_idx; i < _index.size(); i++) {
        const auto& idx_entry = _index[i];

        // stop if key >= end_key (exclusive end)
        if (!end_key.empty() && idx_entry.key >= end_key) {
            break;
        }

        // seek to data offset and read
        _file.seekg(idx_entry.offset, std::ios::beg);
        std::string key = read_string();
        Cell cell = read_cell();

        if (!callback(key, cell)) {
            break; // stop iteration if callback returns false
        }
    }
}

// ============================================
// Read helpers
// ============================================
uint32_t SSTableReader::read_uint32() {
    uint32_t value;
    _file.read(reinterpret_cast<char*>(&value), 4);
    return value;
}

uint64_t SSTableReader::read_uint64() {
    uint64_t value;
    _file.read(reinterpret_cast<char*>(&value), 8);
    return value;
}

std::string SSTableReader::read_string() {
    uint32_t len = read_uint32();
    std::string s(len, '\0');
    _file.read(&s[0], len);
    return s;
}

Cell SSTableReader::read_cell() {
    std::string value = read_string();
    uint64_t timestamp = read_uint64();

    char tomb_byte;
    _file.read(&tomb_byte, 1);
    bool is_tombstone = (tomb_byte != 0);

    return Cell{value, static_cast<int64_t>(timestamp), is_tombstone};
}

}
