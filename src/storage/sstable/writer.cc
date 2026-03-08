#include "writer.hh"
#include <stdexcept>

namespace scylla {

SSTableWriter::SSTableWriter(const std::string& path) : _path(path) {
    _file.open(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!_file.is_open()) {
        throw std::runtime_error("Failed to create SSTable: " + path);
    }
}

SSTableWriter::~SSTableWriter() {
    if (_file.is_open() && !_finished) {
        // incomplete write - delete the file
        _file.close();
        std::remove(_path.c_str());
    }
}

void SSTableWriter::add(const std::string &key, const Cell &cell) {
    if (_finished) throw std::runtime_error("Cannot add to finished SSTableWriter");

    // check sorted order
    if (!_last_key.empty() && key <= _last_key) {
        throw std::runtime_error("SSTable entries must be added in sorted key order");
    }
    _last_key = key;

    // record offset for index
    uint64_t offset = _file.tellp();
    _index.push_back({key, offset});

    // write entry: [key_length][key][value_len][value][timestamp][is_tombstone]
    write_string(key);
    write_string(cell.value);
    write_uint64(static_cast<uint64_t>(cell.timestamp));

    char tomb = cell.is_tombstone ? 1 : 0;
    write_bytes(&tomb, 1);

    _entry_count++;
}

void SSTableWriter::finish() {
    if (_finished) return;

    // record where index starts
    uint64_t index_offset = _file.tellp();

    // write index section
    for (const auto& entry : _index) {
        write_string(entry.key);
        write_uint64(entry.offset);
    }

    // write footer: [index_offset][entry_count][MAGIC]
    write_uint64(index_offset);
    write_uint32(static_cast<uint32_t>(_entry_count));
    write_uint32(MAGIC);

    _file.flush();
    _file.close();
    _finished = true;
}

// helpers
void SSTableWriter::write_uint32(uint32_t value) {
    _file.write(reinterpret_cast<const char*>(&value), 4);
}

void SSTableWriter::write_uint64(uint64_t value) {
    _file.write(reinterpret_cast<const char*>(&value), 8);
}

void SSTableWriter::write_bytes(const char *data, size_t len) {
    _file.write(data, len);
}

void SSTableWriter::write_string(const std::string &s) {
    uint32_t len = static_cast<uint32_t>(s.size());
    write_uint32(len);
    _file.write(s.data(), s.size());
}

}
