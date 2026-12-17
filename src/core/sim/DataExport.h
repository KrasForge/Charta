#pragma once

#include "core/detail/MiniJson.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace IKore::sim {

enum class ExportFormat { Csv, Json };

class DataExporter {
public:
    DataExporter() = default;

    void begin(std::ostream& out, ExportFormat fmt, std::vector<std::string> columns) {
        stream_ = &out;
        fmt_ = fmt;
        cols_ = std::move(columns);
        rows_ = 0;
        closed_ = false;
        if (fmt_ == ExportFormat::Csv) {
            std::string hdr;
            for (std::size_t i = 0; i < cols_.size(); ++i) {
                if (i > 0) hdr.push_back(',');
                hdr += cols_[i];
            }
            hdr.push_back('\n');
            (*stream_) << hdr;
        } else {
            (*stream_) << "[\n";
        }
    }

    bool enabled() const { return stream_ != nullptr && !closed_; }
    std::size_t rowCount() const { return rows_; }

    void setPrecision(int sigDigits) {
        if (sigDigits > 0) prec_ = sigDigits;
    }

    void record(const std::vector<double>& vals) {
        if (!enabled()) return;
        std::string buf;
        if (fmt_ == ExportFormat::Csv) {
            for (std::size_t i = 0; i < vals.size(); ++i) {
                if (i > 0) buf.push_back(',');
                IKore::charta_internal::appendCompactNum(buf, vals[i], prec_, 9.0e15);
            }
            buf.push_back('\n');
        } else {
            if (rows_ > 0) buf += ",\n";
            buf += "  {";
            const std::size_t n = std::min(cols_.size(), vals.size());
            for (std::size_t i = 0; i < n; ++i) {
                if (i > 0) buf += ", ";
                buf.push_back('"');
                IKore::charta_internal::appendEscapedJson(buf, cols_[i]);
                buf += "\":";
                IKore::charta_internal::appendCompactNum(buf, vals[i], prec_, 9.0e15);
            }
            buf.push_back('}');
        }
        (*stream_) << buf;
        ++rows_;
    }

    void end() {
        if (stream_ == nullptr || closed_) return;
        if (fmt_ == ExportFormat::Json) {
            if (rows_ > 0) (*stream_) << '\n';
            (*stream_) << "]\n";
        }
        stream_->flush();
        closed_ = true;
        stream_ = nullptr;
    }

private:
    std::ostream* stream_ = nullptr;
    ExportFormat fmt_ = ExportFormat::Csv;
    std::vector<std::string> cols_;
    std::size_t rows_ = 0;
    int prec_ = 9;
    bool closed_ = false;
};

} // namespace IKore::sim
