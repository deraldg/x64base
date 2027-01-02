// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: agent objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_agent.hpp"

#include "cli/agents.hpp"
#include "dot/dot_transaction.hpp"

#include <utility>

namespace dottalk::dot {
namespace {

// What Run() gives.
class AgentResult final : public Object {
public:
    explicit AgentResult(cli::agents::Result result) : result_(std::move(result)) {}
    std::string title() const override { return "AgentResult"; }
    Value get(const std::string& name) const override
    {
        if (name == "VERDICT") return result_.verdict;
        if (name == "ITEMS") return number(result_.items);
        if (name == "OUTPUT") return result_.output;
        if (name == "MESSAGE") return result_.message;
        return Object::get(name);
    }
private:
    const cli::agents::Result result_;
};

class AgentObject final : public Object {
public:
    explicit AgentObject(const cli::agents::Agent& agent) : agent_(agent) {}
    std::string title() const override { return "Agent"; }
    Value get(const std::string& name) const override
    {
        if (name == "NAME") return agent_.id;
        if (name == "SUMMARY") return agent_.summary;
        if (name == "INPUTS") return agent_.inputs;
        if (name == "EFFECT") return std::string(cli::agents::effect_name(agent_.effect));
        if (name == "ENGINE") return std::string(cli::agents::engine_name(agent_.engine));
        if (name == "STATUS") return agent_.status;
        return Object::get(name);
    }
    Value call(const std::string& name, const std::vector<Value>& args) override
    {
        if (name != "RUN") return Object::call(name, args);
        if (args.size() > 1) raise(Message::FuncParamCount, {{"name", name}, {"expected", "0-1"}, {"actual", std::to_string(args.size())}});
        const auto* text = args.empty() ? nullptr : std::get_if<std::string>(&args[0]);
        if (!args.empty() && !text) wrong_kind("Run( )", args[0]);
        // An agent can write tables and files, which no rollback undoes.
        if (transaction::open()) raise(Message::DotContext, {{"word", "AGENT"}, {"context", message(Message::DotInTransaction)}});
        cli::agents::Result result = cli::agents::run_quiet(agent_.id, "INLINE", text ? *text : std::string());
        if (result.verdict == "REFUSED" || result.verdict == "FAILED")
            raise(Message::DotAgent, {{"name", agent_.id}, {"reason", result.message}});
        return std::make_shared<AgentResult>(std::move(result));
    }
private:
    const cli::agents::Agent& agent_;   // of the registry, which lasts
};

} // namespace

Value agent_object(const Value& name)
{
    if (is_null(name)) return {};
    const auto* id = std::get_if<std::string>(&name);
    if (!id) wrong_kind("AGENT", name);
    const auto* agent = cli::agents::find(*id);
    if (!agent) raise(Message::DotAgentMissing, {{"name", *id}});
    return std::make_shared<AgentObject>(*agent);
}

} // namespace dottalk::dot
