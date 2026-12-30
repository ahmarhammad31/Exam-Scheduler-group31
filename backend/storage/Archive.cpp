#include "Archive.h"

#include <cstring>
#include <fstream>
#include <stdexcept>

#include "../algo/Huffman.h"
#include "../ds/HashTable.h"

namespace {

// Each list is written as its length and then its records.
template <typename T>
void pack(std::string& out, const DynamicArray<T>& records) {
    huffman::addNumber(out, static_cast<std::uint32_t>(records.size()));
    if (!records.empty()) out.append(reinterpret_cast<const char*>(records.begin()), records.size() * sizeof(T));
}

template <typename T>
DynamicArray<T> unpack(const std::string& text, std::size_t& at) {
    std::uint32_t count = huffman::readNumber(text, at);
    if (count > (text.size() - at) / sizeof(T)) throw std::runtime_error("the archived semester is cut short");
    DynamicArray<T> records(count, T());
    if (count > 0) std::memcpy(records.begin(), text.data() + at, count * sizeof(T));
    at += count * sizeof(T);
    return records;
}

}  // namespace

Archive::Archive(const std::filesystem::path& folder) : path_(folder / "archive.huf"), index_(folder / "archive.idx") {
    entries_ = index_.readAll();
}

ArchiveRecord Archive::add(const std::string& name, const Semester& semester, std::int64_t now) {
    std::string text;
    pack(text, semester.data.rooms);
    pack(text, semester.data.invigilators);
    pack(text, semester.data.students);
    pack(text, semester.data.courses);
    pack(text, semester.data.enrolments);
    pack(text, semester.exams);
    pack(text, DynamicArray<ConfigRecord>(1, semester.config));
    std::string packed = huffman::compress(text);

    ArchiveRecord entry;
    if (!setText(entry.name, name)) throw std::invalid_argument("the name of the semester is too long");
    entry.offset = std::filesystem::exists(path_) ? std::filesystem::file_size(path_) : 0;
    entry.checksum = hashKey(text);
    entry.createdAt = now;
    entry.compressedSize = static_cast<std::uint32_t>(packed.size());
    entry.originalSize = static_cast<std::uint32_t>(text.size());

    std::ofstream out(path_, std::ios::binary | std::ios::app);
    out.write(packed.data(), static_cast<std::streamsize>(packed.size()));
    out.close();
    if (!out) throw std::runtime_error("cannot write " + path_.string());
    index_.append(entry);  // last, so a crash before this only leaves unused bytes in archive.huf
    entries_.push(entry);
    return entry;
}

Semester Archive::read(std::uint32_t id) const {
    const ArchiveRecord& entry = entries_[id];
    std::string packed(entry.compressedSize, '\0');
    std::ifstream in(path_, std::ios::binary);
    in.seekg(static_cast<std::streamoff>(entry.offset));
    in.read(&packed[0], static_cast<std::streamsize>(packed.size()));
    if (!in) throw std::runtime_error("cannot read " + path_.string());
    std::string text = huffman::decompress(packed);
    if (hashKey(text) != entry.checksum) throw std::runtime_error("the archived semester is damaged");

    Semester semester;
    std::size_t at = 0;
    semester.data.rooms = unpack<RoomRecord>(text, at);
    semester.data.invigilators = unpack<InvigilatorRecord>(text, at);
    semester.data.students = unpack<StudentRecord>(text, at);
    semester.data.courses = unpack<CourseRecord>(text, at);
    semester.data.enrolments = unpack<EnrolmentRecord>(text, at);
    semester.exams = unpack<ExamRecord>(text, at);
    DynamicArray<ConfigRecord> config = unpack<ConfigRecord>(text, at);
    if (config.size() != 1) throw std::runtime_error("the archived semester has no settings");
    semester.config = config[0];
    checkDataset(semester.data);
    return semester;
}
