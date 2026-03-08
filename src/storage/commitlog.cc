#include "commitlog.hh"
#include <stdexcept>
#include <vector>
#include <filesystem>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#endif

#include "crc32.hh"

namespace scylla {

CommitLog::CommitLog(const std::string &path) : _path(path) {
    // open file for read/write, create if not exists
    _file.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!_file.is_open()) {
        // file doesn't exist, create it
        _file.open(path, std::ios::out | std::ios::binary);
        _file.close();
        // reopen for read/write
        _file.open(path, std::ios::in | std::ios::out | std::ios::binary);
    }

    // get file size
    _file.seekg(0, std::ios::end);
    _size = _file.tellg();
    _file.seekp(0, std::ios::end); // position for appending
}

CommitLog::~CommitLog() {
    if (_file.is_open()) {
        _file.close();
    }
}

void CommitLog::append(const std::string& key, const std::string& value, timestamp_t ts, bool is_tombstone) {
    // Build entry buffer
    // Format: [key_len][key][value_len][value][timestamp][is_tombstone]
    std::vector<char> buffer;

    // key
    uint32_t key_len = key.size();
    buffer.insert(buffer.end(), reinterpret_cast<char*>(&key_len), reinterpret_cast<char*>(&key_len) + 4);
    buffer.insert(buffer.end(), key.begin(), key.end());

    // value
    uint32_t value_len = value.size();
    buffer.insert(buffer.end(), reinterpret_cast<char*>(&value_len), reinterpret_cast<char*>(&value_len) + 4);
    buffer.insert(buffer.end(), value.begin(), value.end());

    // timestamp
    buffer.insert(buffer.end(), reinterpret_cast<char*>(&ts), reinterpret_cast<char*>(&ts) + 8);

    // is_tombstone
    char tomb = is_tombstone ? 1 : 0;
    buffer.push_back(tomb);

    // compute checksum
    uint32_t checksum = compute_checksum(buffer.data(), buffer.size());

    // write: [entry_len][checksum][buffer]
    uint32_t entry_len = buffer.size();
    write_uint32(entry_len);
    write_uint32(checksum);
    write_bytes(buffer.data(), buffer.size());

    _size += 4 + 4 + entry_len; // entry_len + checksum + data
}

void CommitLog::sync() {
    _file.flush();
    
    // Quick fsync workaround for true durability
#ifndef _WIN32
    int fd = ::open(_path.c_str(), O_RDONLY);
    if (fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
#endif
    // TODO: Windows support with _commit()
    // TODO: tiep trinh - use POSIX in the future
}

void CommitLog::replay(ReplayCallback callback) {
    _file.seekg(0, std::ios::beg); // rewind to beginning

    while (_file.good() && _file.peek() != EOF) {
        // read entry length and checksum
        uint32_t entry_len = read_uint32();
        uint32_t stored_checksum = read_uint32();

        if (!_file.good()) break;

        // read entry data
        std::vector<char> buffer(entry_len);
        _file.read(buffer.data(), entry_len);

        if (!_file.good()) break;

        // verify checksum
        uint32_t computed_checksum = compute_checksum(buffer.data(), buffer.size());
        if (computed_checksum != stored_checksum) {
            throw std::runtime_error("CommitLog: checksum mismatch during replay - corruption detected");
        }

        // parse entry
        size_t pos = 0;

        // key
        uint32_t key_len = *reinterpret_cast<uint32_t*>(&buffer[pos]);
        pos += 4;
        std::string key(buffer.begin() + pos, buffer.begin() + pos + key_len);
        pos += key_len;

        // value
        uint32_t value_len = *reinterpret_cast<uint32_t*>(&buffer[pos]);
        pos += 4;
        std::string value(buffer.begin() + pos, buffer.begin() + pos + value_len);
        pos += value_len;

        // timestamp
        timestamp_t ts = *reinterpret_cast<timestamp_t*>(&buffer[pos]);
        pos += 8;

        // is_tombstone
        bool is_tombstone = buffer[pos] != 0;

        // invoke callback
        callback(key, value, ts, is_tombstone);
    }

    // reset to end for appending
    _file.clear(); // clear EOF flag
    _file.seekp(0, std::ios::end);
}

size_t CommitLog::size() const {
    return _size;
}

void CommitLog::discard() {
    if (_file.is_open()) {
        _file.close();
    }
    std::filesystem::remove(_path);
    _size = 0;
}

// private helpers
void CommitLog::write_uint32(uint32_t value) {
    _file.write(reinterpret_cast<char*>(&value), 4);
}

void CommitLog::write_uint64(uint64_t value) {
    _file.write(reinterpret_cast<char*>(&value), 8);
}

void CommitLog::write_bytes(const char* data, size_t len) {
    _file.write(data, len);
}

uint32_t CommitLog::read_uint32() {
    uint32_t value;
    _file.read(reinterpret_cast<char*>(&value), 4);
    return value;
}

uint64_t CommitLog::read_uint64() {
    uint64_t value;
    _file.read(reinterpret_cast<char*>(&value), 8);
    return value;
}

std::string CommitLog::read_bytes(size_t len) {
    std::string result(len, '\0');
    _file.read(result.data(), len);
    return result;
}

uint32_t CommitLog::compute_checksum(const char *data, size_t len) {
    return CRC32::compute(data, len);
}

}
