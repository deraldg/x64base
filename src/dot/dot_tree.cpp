// @dottalk.file v1
// subsystem: dot
// layer: source
// owns: reading the tree behind TREE and WALK
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_tree.hpp"

#include "cli/temporary_workspace.hpp"
#include "dot/dot_query.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <functional>
#include <set>

namespace dottalk::dot {
namespace {

// -1, 0 or 1. NULL comes first, and text goes letter by letter, as in the ORDER BY of SQLSEL.
int order_of(const Value& a, const Value& b)
{
    if (is_number(a) && is_number(b)) return compare_numbers(a, b);
    if (a.index() != b.index()) return a.index() < b.index() ? -1 : 1;
    const auto by = [](const auto& x, const auto& y) { return x < y ? -1 : y < x ? 1 : 0; };
    if (auto* s = std::get_if<std::string>(&a)) return by(*s, std::get<std::string>(b));
    if (auto* l = std::get_if<bool>(&a)) return by(*l, std::get<bool>(b));
    if (auto* d = std::get_if<Date>(&a)) return by(d->days, std::get<Date>(b).days);
    if (auto* t = std::get_if<DateTime>(&a)) return by(t->milliseconds, std::get<DateTime>(b).milliseconds);
    return 0;
}

// A parent that is NULL, blank or zero means that there is none (DL77).
bool names_a_row(const Value& key)
{
    if (is_null(key)) return false;
    if (auto* s = std::get_if<std::string>(&key)) return !s->empty();
    return !is_number(key) || to_double(key) != 0;
}

// An example of what such a column holds.
Value sample(char type)
{
    switch (type) {
    case 'N': case 'F': case 'I': case 'Y': case 'B': return number(1);
    case 'D': return Date{};
    case 'T': return DateTime{};
    case 'L': return true;
    default: return std::string();
    }
}

Value column_of(const std::string& table, const std::string& name)
{
    namespace tw = cli::temporary_workspace;
    const xbase::DbArea* area = tw::find_table(tw::current(), table);
    if (area) for (const auto& field : area->fields()) if (upper(field.name) == name) return sample(field.type);
    raise(Message::DotMember, {{"kind", table}, {"name", name}});
}

// Reads the rows whose `column` is one of the keys it is asked for. A table without
// an index on that column is read from end to end each time, so it reads the whole
// table once when that would take many requests.
class Source {
public:
    Source(std::string select, std::string column) : select_(std::move(select)), column_(std::move(column)) {}

    using Use = std::function<void(const Value& key, const sqlsel::QueryResult& rows, std::size_t row)>;
    void read(const std::vector<Value>& wanted, const Use& use)
    {
        constexpr std::size_t kKeys = 20, kRequests = 8;
        for (std::size_t from = 0; from < wanted.size();) {
            if (whole_ || wanted.size() - from > kKeys * (kRequests - requests_)) {
                if (!whole_) {
                    rows_ = select_rows(select_);
                    whole_ = true;
                    each(rows_, [&](const Value& key, std::size_t row) { places_[key].push_back(row); });
                }
                const auto found = places_.find(wanted[from]);
                if (found != places_.end()) for (const std::size_t row : found->second) use(found->first, rows_, row);
                ++from;
                continue;
            }
            ++requests_;
            const std::size_t to = std::min(wanted.size(), from + kKeys);
            std::string where = " WHERE " + column_ + (to - from == 1 ? " = " : " IN (");
            for (std::size_t i = from; i < to; ++i) where += (i == from ? "" : ", ") + literal(wanted[i]);
            if (to - from > 1) where += ")";
            // SQLSEL compares text without regard to case, and "01" with "1" as numbers.
            const std::set<Value, KeyBefore> asked(wanted.begin() + static_cast<std::ptrdiff_t>(from), wanted.begin() + static_cast<std::ptrdiff_t>(to));
            const sqlsel::QueryResult rows = select_rows(select_ + where);
            each(rows, [&](const Value& key, std::size_t row) { if (asked.count(key)) use(key, rows, row); });
            from = to;
        }
    }

private:
    const std::string select_, column_;
    std::size_t requests_ = 0;
    bool whole_ = false;
    sqlsel::QueryResult rows_;
    std::map<Value, std::vector<std::size_t>, KeyBefore> places_;

    template <class F> void each(const sqlsel::QueryResult& rows, const F& f) const
    {
        std::size_t at = 0;
        while (at < rows.columns.size() && upper(rows.columns[at].name) != column_) ++at;
        for (std::size_t i = 0; i < rows.rows.size(); ++i) f(cell(rows.columns[at], rows.rows[i], at), i);
    }
};

} // namespace

bool KeyBefore::operator()(const Value& a, const Value& b) const { return order_of(a, b) < 0; }
bool same_key(const Value& a, const Value& b) { return order_of(a, b) == 0; }

TreeNodeRef tree_node(const TreeShape& shape, TableRowRef row)
{
    const Value* key = row->field(shape.key);
    if (!key) raise(Message::DotMember, {{"kind", row->layout().table}, {"name", shape.key}});
    return std::make_shared<TreeNode>(TreeNode{*key, std::move(row)});
}

Tree::Tree(const std::string& table, const TreeShape& shape, const TreeOrder& order, const TreeNodeRef& top, std::size_t levels)
{
    const Value kind = column_of(table, shape.key);
    for (const auto& by : order) (void)column_of(table, by.first);
    const bool linked = !shape.link.empty();
    const std::string& edges = linked ? shape.link : table;
    for (const std::string& name : {shape.parent, linked ? shape.child : shape.parent})
        if (const Value other = column_of(edges, name); other.index() != kind.index()) wrong_kind("TREE KEY", kind, other);
    if (!shape.quantity.empty()) (void)column_of(edges, shape.quantity);

    const LayoutRef layout = layout_of(table);
    std::map<std::uint64_t, TreeNodeRef> by_record;
    std::map<Value, std::vector<TreeNodeRef>, KeyBefore> by_key;   // the items of a link table
    if (top->row->record()) by_record[top->row->record()] = top;
    const auto node_of = [&](const sqlsel::QueryResult& rows, std::size_t i) {
        // A row that is used twice is one object, so a change of it is seen at both places.
        auto row = std::make_shared<TableRow>(layout, rows.columns, rows.rows[i]);
        TreeNodeRef& node = by_record[row->record()];
        if (!node) nodes_.push_back(node = tree_node(shape, std::move(row)));
        return node;
    };

    Source links(linked ? "SELECT " + shape.parent + ", " + shape.child + (shape.quantity.empty() ? "" : ", " + shape.quantity) + " FROM " + edges
                        : "SELECT * FROM " + table, shape.parent);
    Source items("SELECT * FROM " + table, shape.key);
    std::set<Value, KeyBefore> known{top->key};
    std::vector<Value> wanted;
    if (names_a_row(top->key)) wanted.push_back(top->key);
    for (std::size_t level = 0; level < levels && !wanted.empty(); ++level) {
        std::vector<Value> next;
        const auto found = [&](const Value& key) { if (names_a_row(key) && known.insert(key).second) next.push_back(key); };
        if (!linked) {
            links.read(wanted, [&](const Value& parent, const sqlsel::QueryResult& rows, std::size_t i) {
                const TreeNodeRef node = node_of(rows, i);
                below_[parent].push_back({node, number(1)});
                found(node->key);
            });
        } else {
            struct Use { Value parent, child, quantity; };
            std::vector<Use> uses;
            std::vector<Value> missing;
            std::set<Value, KeyBefore> asked;
            links.read(wanted, [&](const Value& parent, const sqlsel::QueryResult& rows, std::size_t i) {
                const Value child = cell(rows.columns[1], rows.rows[i], 1);
                if (!names_a_row(child)) return;
                uses.push_back({parent, child, rows.columns.size() > 2 ? cell(rows.columns[2], rows.rows[i], 2) : number(1)});
                if (!by_key.count(child) && asked.insert(child).second) missing.push_back(child);
            });
            items.read(missing, [&](const Value& key, const sqlsel::QueryResult& rows, std::size_t i) { by_key[key].push_back(node_of(rows, i)); });
            for (Use& use : uses) {
                const auto at = by_key.find(use.child);
                if (at == by_key.end()) continue;   // the link names no row
                for (const TreeNodeRef& node : at->second) below_[use.parent].push_back({node, use.quantity});
                found(use.child);
            }
        }
        wanted = std::move(next);
    }

    for (auto& [parent, children] : below_)
        std::stable_sort(children.begin(), children.end(), [&](const TreeChild& a, const TreeChild& b) {
            for (const auto& [column, down] : order)
                if (const int c = order_of(*a.node->row->field(column), *b.node->row->field(column)); c != 0) return down ? c > 0 : c < 0;
            return order_of(a.node->key, b.node->key) < 0;
        });
}

const std::vector<TreeChild>& Tree::below(const Value& key) const
{
    static const std::vector<TreeChild> none;
    const auto found = names_a_row(key) ? below_.find(key) : below_.end();
    return found == below_.end() ? none : found->second;
}

} // namespace dottalk::dot
