#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>

#include "../ds/DynamicArray.h"
#include "../models/Records.h"

// A file of fixed-size records: one FileHeader, then record 0, record 1, and so on.
// Record n starts at sizeof(FileHeader) + n * sizeof(T), so reading or updating it is one seek, O(1).
// Not thread-safe: only the worker thread may use it.
template <typename T>
class BinaryFile {
    static_assert(std::is_trivially_copyable_v<T>, "records must be plain data");

public:
    // Opens the file, or creates an empty one if it does not exist yet.
    explicit BinaryFile(const std::filesystem::path& path) : path_(path) {
        if (path_.has_parent_path()) std::filesystem::create_directories(path_.parent_path());
        if (!std::filesystem::exists(path_) || std::filesystem::file_size(path_) == 0)
            writeNewFile(path_, DynamicArray<T>());
        open();
    }

    std::uint32_t count() const { return header_.recordCount; }

    // O(1)
    T read(std::uint32_t n) {
        checkNumber(n);
        T record;
        file_.seekg(offsetOf(n));
        file_.read(reinterpret_cast<char*>(&record), sizeof(T));
        checkFile("read");
        return record;
    }

    // Adds a record at the end and returns its number. O(1)
    // The record is written before the new count, so a crash in between loses only this record.
    std::uint32_t append(const T& record) {
        std::uint32_t n = header_.recordCount;
        writeAt(n, record);
        FileHeader updated = header_;
        ++updated.recordCount;
        file_.seekp(0);
        file_.write(reinterpret_cast<const char*>(&updated), sizeof(updated));
        file_.flush();
        checkFile("write");
        header_ = updated;
        return n;
    }

    // Overwrites one existing record. O(1)
    void update(std::uint32_t n, const T& record) {
        checkNumber(n);
        writeAt(n, record);
    }

    // Reads every record at once. Used at start-up to rebuild the structures in memory. O(n)
    DynamicArray<T> readAll() {
        DynamicArray<T> records(header_.recordCount, T());
        if (records.empty()) return records;
        file_.seekg(offsetOf(0));
        file_.read(reinterpret_cast<char*>(records.begin()),
                   static_cast<std::streamsize>(records.size() * sizeof(T)));
        checkFile("read");
        return records;
    }

    // Replaces the whole content, for example after an import. O(n)
    // Writes a second file and then swaps it in, so a crash never leaves a half-written file.
    void replaceAll(const DynamicArray<T>& records) {
        std::filesystem::path temporary = path_;
        temporary += ".tmp";
        writeNewFile(temporary, records);
        file_.close();
        std::error_code error;
        std::filesystem::rename(temporary, path_, error);
        open();
        if (error) throw std::runtime_error("cannot replace " + path_.string() + ": " + error.message());
    }

private:
    static std::streamoff offsetOf(std::uint32_t n) {
        return static_cast<std::streamoff>(sizeof(FileHeader)) +
               static_cast<std::streamoff>(n) * static_cast<std::streamoff>(sizeof(T));
    }

    static void writeNewFile(const std::filesystem::path& path, const DynamicArray<T>& records) {
        FileHeader header;
        header.recordSize = static_cast<std::uint16_t>(sizeof(T));
        header.recordCount = static_cast<std::uint32_t>(records.size());
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(&header), sizeof(header));
        if (!records.empty())
            out.write(reinterpret_cast<const char*>(records.begin()),
                      static_cast<std::streamsize>(records.size() * sizeof(T)));
        out.close();
        if (!out) throw std::runtime_error("cannot write " + path.string());
    }

    void open() {
        file_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
        if (!file_) throw std::runtime_error("cannot open " + path_.string());
        FileHeader found;
        file_.read(reinterpret_cast<char*>(&found), sizeof(found));
        checkFile("read the header of");

        FileHeader expected;
        if (std::string(found.magic, 4) != std::string(expected.magic, 4))
            throw std::runtime_error(path_.string() + " is not an ExamPlan file");
        if (found.version != expected.version || found.recordSize != sizeof(T))
            throw std::runtime_error(path_.string() + " was made by a different version");
        if (std::filesystem::file_size(path_) < static_cast<std::uintmax_t>(offsetOf(found.recordCount)))
            throw std::runtime_error(path_.string() + " is cut short");
        header_ = found;
    }

    void writeAt(std::uint32_t n, const T& record) {
        file_.seekp(offsetOf(n));
        file_.write(reinterpret_cast<const char*>(&record), sizeof(T));
        file_.flush();
        checkFile("write");
    }

    void checkNumber(std::uint32_t n) const {
        if (n >= header_.recordCount)
            throw std::out_of_range("record " + std::to_string(n) + " is not in " + path_.string());
    }

    void checkFile(const char* action) {
        if (file_) return;
        file_.clear();  // so that later calls can still work
        throw std::runtime_error(std::string("cannot ") + action + " " + path_.string());
    }

    std::filesystem::path path_;
    std::fstream file_;
    FileHeader header_;
};
