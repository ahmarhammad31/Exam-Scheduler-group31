#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#include "../ds/DynamicArray.h"
#include "../models/Records.h"
#include "BinaryFile.h"
#include "Dataset.h"

// One finished semester: the imported data, the settings and the timetable.
struct Semester {
    Dataset data;
    ConfigRecord config;
    DynamicArray<ExamRecord> exams;
};

// Finished semesters, compressed with Huffman coding.
// archive.huf holds the compressed semesters one after another. archive.idx holds the offset of each,
// so one semester is read with a single seek and the others are not touched.
// Not thread-safe: only the worker thread may use it.
class Archive {
public:
    explicit Archive(const std::filesystem::path& folder);

    // Returns the new entry with its sizes.
    ArchiveRecord add(const std::string& name, const Semester& semester, std::int64_t now);

    // Throws if the archive is damaged.
    Semester read(std::uint32_t id) const;

    const DynamicArray<ArchiveRecord>& list() const { return entries_; }

private:
    std::filesystem::path path_;
    BinaryFile<ArchiveRecord> index_;
    DynamicArray<ArchiveRecord> entries_;
};
