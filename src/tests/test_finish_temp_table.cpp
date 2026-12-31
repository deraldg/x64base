// Standalone C++17 regression. Run with a fresh, unused scratch directory.
#include "../cli/finish_temp_table.hpp"
#include <fstream>
#include <string>

namespace fs = std::filesystem;

struct FaultStream {
    std::ofstream file;
    bool fail_flush;
    bool fail_close;
    bool flushed = false;
    bool closed = false;

    void flush() {
        file.flush();
        flushed = true;
        if (fail_flush) file.setstate(std::ios::badbit);
    }
    void close() {
        file.close();
        closed = true;
        // Prove that a flush failure is remembered even if close clears it.
        if (fail_flush) file.clear();
        if (fail_close) file.setstate(std::ios::failbit);
    }
    explicit operator bool() const { return static_cast<bool>(file); }
};

int main(int argc, char** argv) {
    if (argc != 2 || !fs::create_directory(argv[1])) return 2;
    const fs::path dir(argv[1]);
    const auto original = dir / "original.dbf";
    const auto temp = dir / "packed.tmp.dbf";
    std::ofstream(original) << "original";
    for (int fault = 0; fault != 4; ++fault) {
        FaultStream out{std::ofstream(temp), (fault & 1) != 0, (fault & 2) != 0};
        out.file << "new";
        const bool ready = cli::finish_temp_table(out, temp);
        if (!out.flushed || !out.closed || out.file.is_open() || ready != (fault == 0)
            || fs::exists(temp) != ready) return 3;
        std::string value;
        std::ifstream(original) >> value;
        if (value != "original") return 4;
        if (ready) fs::remove(temp);
    }
    struct FaultMemo {
        std::ofstream file;
        bool fail_close;
        bool closed = false;
        bool close_after_flush() {
            file.close();
            closed = true;
            return file && !fail_close;
        }
    };
    const auto sidecar = dir / "original.dtx";
    const auto memo_temp = dir / "packed.tmp.dtx";
    std::ofstream(sidecar) << "memo";
    using Result = cli::PairCloseResult;
    const Result expected[] = {Result::Ok, Result::DbfFailed, Result::DtxFailed, Result::BothFailed};
    for (int fault = 0; fault != 4; ++fault) {
        FaultStream dbf{std::ofstream(temp), false, (fault & 1) != 0};
        FaultMemo dtx{std::ofstream(memo_temp), (fault & 2) != 0};
        dbf.file << "new";
        dtx.file << "new-memo";
        dbf.flush();
        dtx.file.flush();
        if (!dbf || !dtx.file) return 5;
        const auto result = cli::close_flushed_pair(dbf, dtx, temp, memo_temp);
        if (result != expected[fault] || !dbf.closed || !dtx.closed
            || dbf.file.is_open() || dtx.file.is_open()) return 6;
        if (fs::exists(temp) != (fault == 0) || fs::exists(memo_temp) != (fault == 0)) return 7;
        std::string table_value, memo_value;
        std::ifstream(original) >> table_value;
        std::ifstream(sidecar) >> memo_value;
        if (table_value != "original" || memo_value != "memo") return 8;
        if (!fault) {
            fs::remove(temp);
            fs::remove(memo_temp);
        }
    }
    fs::remove(sidecar);
    fs::remove(original);
    fs::remove(dir);
    return 0;
}
