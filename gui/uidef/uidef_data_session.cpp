// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the uidef::data seam over the Workbench's serialized engine session
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_session.cpp -- see uidef_data_session.hpp.
#include "uidef_data_session.hpp"
#include "workbench_session.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <type_traits>

// uidef_data_local.cpp's shutdown() calls the host's release. The Workbench
// has no wx_host.cpp: its session destroys the engine on its own worker, and
// this provider never forwards shutdown(), so the release is empty here. Link
// this file only where wx_host.cpp is not linked (the Workbench and its tests).
void uidef_host_release() {}

namespace {

using dottalk::workbench::WorkbenchSession;

// Runs calls on the session worker. Remembers the worker's thread id the first
// time it runs there, so a call made from the worker runs directly.
class Marshal {
public:
    explicit Marshal(WorkbenchSession& s) : session_(s) {}

    template <class F> auto run(F&& f) -> std::invoke_result_t<F&> {
        using R = std::invoke_result_t<F&>;
        if (on_worker()) return f();
        if constexpr (std::is_void_v<R>) {
            session_.on_engine([&] { note_worker(); f(); }).get();
        } else {
            std::optional<R> out;
            session_.on_engine([&] { note_worker(); out.emplace(f()); }).get();
            return std::move(*out);
        }
    }

    // For destructors: never throws. False when the session is closed.
    template <class F> bool try_run(F&& f) noexcept {
        try { run(std::forward<F>(f)); return true; } catch (...) { return false; }
    }

private:
    bool on_worker() const {
        const auto id = worker_.load();
        return id != std::thread::id{} && id == std::this_thread::get_id();
    }
    void note_worker() { worker_.store(std::this_thread::get_id()); }

    WorkbenchSession& session_;
    std::atomic<std::thread::id> worker_{};
};

class SessionCursor final : public uidef::data::Cursor {
public:
    SessionCursor(std::shared_ptr<Marshal> m, std::unique_ptr<uidef::data::Cursor> inner)
        : m_(std::move(m)), inner_(std::move(inner)), slot_(inner_ ? inner_->slot() : -1) {}

    // The inner cursor holds engine traversal state (DbTupleStream), so it dies
    // on the worker. If the session is already closed the engine is gone and
    // its destructor would touch freed state: leak it instead.
    ~SessionCursor() override {
        if (!inner_) return;
        auto* raw = inner_.release();
        if (!m_->try_run([raw] { delete raw; })) { /* session closed: leaked on purpose */ }
    }

    int slot() const override { return slot_; }
    void set_order_physical() override { m_->run([&] { inner_->set_order_physical(); }); }
    void set_order_ordered() override { m_->run([&] { inner_->set_order_ordered(); }); }
    void set_filter(const std::string& e) override { m_->run([&] { inner_->set_filter(e); }); }
    void focus() override { m_->run([&] { inner_->focus(); }); }
    std::vector<dottalk::TupleRow> page(std::size_t n) override {
        return m_->run([&] { return inner_->page(n); });
    }
    std::string status(std::uint64_t recno) override {
        return m_->run([&] { return inner_->status(recno); });
    }
    bool field_text(const std::string& field, std::string& value, char& type) override {
        return m_->run([&] { return inner_->field_text(field, value, type); });
    }

private:
    std::shared_ptr<Marshal> m_;
    std::unique_ptr<uidef::data::Cursor> inner_;
    int slot_;
};

class SessionProvider final : public uidef::data::Provider {
public:
    SessionProvider(WorkbenchSession& s, uidef::data::Provider& inner)
        : m_(std::make_shared<Marshal>(s)), inner_(inner) {}

    void attach(const std::vector<uidef::data::Relation>& r, const std::string& anchor) override {
        m_->run([&] { inner_.attach(r, anchor); });
    }
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string& spec, int slot,
                                                const std::string& anchor) override {
        auto inner = m_->run([&] { return inner_.cursor(spec, slot, anchor); });
        return std::make_unique<SessionCursor>(m_, std::move(inner));
    }
    void home() override { m_->run([&] { inner_.home(); }); }
    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        return m_->run([&] { return inner_.describe(slot); });
    }

    uidef::data::EditField edit_begin(int slot, std::uint64_t record, const std::string& field) override {
        return m_->run([&] { return inner_.edit_begin(slot, record, field); });
    }
    std::string edit_stage(int slot, const uidef::data::EditField& f, const std::string& value) override {
        return m_->run([&] { return inner_.edit_stage(slot, f, value); });
    }
    std::string edit_finish(int slot, bool commit) override {
        return m_->run([&] { return inner_.edit_finish(slot, commit); });
    }

    uidef::data::EditField row_delete_begin(int slot, std::uint64_t record) override {
        return m_->run([&] { return inner_.row_delete_begin(slot, record); });
    }
    std::string row_delete(int slot, const uidef::data::EditField& row) override {
        return m_->run([&] { return inner_.row_delete(slot, row); });
    }
    uidef::data::NewRow row_add_begin(int slot) override {
        return m_->run([&] { return inner_.row_add_begin(slot); });
    }
    std::string row_add(int slot, const std::vector<std::pair<std::string, std::string>>& values,
                        std::string& key) override {
        return m_->run([&] { return inner_.row_add(slot, values, key); });
    }
    std::uint64_t row_of_key(int slot, const std::string& key) override {
        return m_->run([&] { return inner_.row_of_key(slot, key); });
    }

    int match_count(const std::string& child) override {
        return m_->run([&] { return inner_.match_count(child); });
    }
    std::vector<std::string> tree_lines(int depth) override {
        return m_->run([&] { return inner_.tree_lines(depth); });
    }

    // The session owns relations' lifetime, CLOSE ALL and SHUTDOWN.
    void detach() override {}
    void close_all() override {}
    void shutdown() override {}

private:
    std::shared_ptr<Marshal> m_;
    uidef::data::Provider& inner_;
};

} // namespace

namespace uidef::data {
std::unique_ptr<Provider> make_session_provider(dottalk::workbench::WorkbenchSession& session,
                                                Provider& inner) {
    return std::make_unique<SessionProvider>(session, inner);
}
} // namespace uidef::data
