// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|UPDATE
// command: UPDATE
// category: sql
// status: supported
// noargs: usage
// effect: update-records
// mutates: table-data
// usage-access: UPDATE USAGE
// summary:
//   Update records in the current DBF work area using SQL-like SET/WHERE syntax.
//
// usage:
//   UPDATE USAGE
//   UPDATE SET <field>=<value>[, ...] [WHERE <expr>]
//
// examples:
//   UPDATE SET GPA=3.5 WHERE SID = 1001
//   UPDATE SET MAJOR="CSCI" WHERE MAJOR = "CS"
//
// notes:
//   UPDATE USAGE prints usage before open-table checks.
//   UPDATE without WHERE may update all visible records depending on implementation.
//   Use WHERE intentionally.
//   A field in WHERE that the table does not have is refused before any row changes.
//
// risk:
//   requires_open_table: yes except usage
//   scans_records: yes
//   mutates_table_data: yes
//
// related:
//   SQL
//   INSERT
//   SQLERASE
//
#include "xbase.hpp"
#include "cli/key_index.hpp"
#include <cstdint>
#include <vector>
#include "xbase_field_getters.hpp"
// AIF-156: the shared constraint gate. THIS FILE IS THE *LEGACY* INSERT/UPDATE
// VERB, NOT SQLSEL. PKPOLICY's arms T5 and T6 measure SQLSEL INSERT and SQLSEL
// UPDATE, which reach the buffer through evaluate_store_expression and are
// gated there -- and this pair is a SECOND, INDEPENDENT door registered at
// shell_commands.cpp:458-459 as the bare verbs INSERT and UPDATE. Three arms
// green said nothing whatever about this path.
#include "xbase_cli.hpp"
#include "textio.hpp"
#include "expr/sql_normalize.hpp"
#include <cctype>
#include <cmath>
#include "cli/command_output.hpp"
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

namespace sqlmini {
enum class TokK { Ident, String, Number, Eq, Ne, Gt, Lt, Ge, Le, And, Or, Not, LParen, RParen, End };
struct Tok { TokK k; std::string text; };
static inline std::string up(std::string s){ for(char& c: s) c=(char)std::toupper((unsigned char)c); return s; }
static inline bool isdigitc(char c){ return c>='0' && c<='9'; }
static inline bool iswordc(char c){ return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'; }
static std::vector<Tok> lex(const std::string& s){
    std::vector<Tok> out; size_t i=0,n=s.size();
    auto push=[&](TokK k, std::string v={}){ out.push_back({k,std::move(v)}); };
    while(i<n){
        char c=s[i];
        if(c==' '||c=='\t'||c=='\r'||c=='\n'){ ++i; continue; }
        if(c=='\'' || c=='"'){
            char q=c; std::string buf; ++i;
            while(i<n){
                char d=s[i++];
                if(d==q){ if(i<n && s[i]==q){ buf.push_back(q); ++i; continue; } break; }
                buf.push_back(d);
            }
            push(TokK::String, buf); continue;
        }
        if(isdigitc(c)){
            size_t j=i+1; bool dot=false;
            while(j<n){ char d=s[j]; if(isdigitc(d)){++j;continue;} if(d=='.'&&!dot){dot=true;++j;continue;} break; }
            push(TokK::Number, s.substr(i,j-i)); i=j; continue;
        }
        if(std::isalpha((unsigned char)c) || c=='_'){
            size_t j=i+1; while(j<n && (std::isalnum((unsigned char)s[j])||s[j]=='_')) ++j;
            std::string w = up(s.substr(i,j-i));
            if(w==".AND."||w=="AND"){ push(TokK::And); i=j; continue; }
            if(w==".OR." ||w=="OR"){  push(TokK::Or);  i=j; continue; }
            if(w==".NOT."||w=="NOT"){ push(TokK::Not); i=j; continue; }
            push(TokK::Ident, w); i=j; continue;
        }
        if(i+1<n){
            char d=s[i+1];
            if(c=='<'&&d=='>'){ push(TokK::Ne); i+=2; continue; }
            if(c=='<'&&d=='='){ push(TokK::Le); i+=2; continue; }
            if(c=='>'&&d=='='){ push(TokK::Ge); i+=2; continue; }
        }
        if(c=='='){ push(TokK::Eq); ++i; continue; }
        if(c=='<'){ push(TokK::Lt); ++i; continue; }
        if(c=='>'){ push(TokK::Gt); ++i; continue; }
        if(c=='('){ push(TokK::LParen); ++i; continue; }
        if(c==')'){ push(TokK::RParen); ++i; continue; }
        ++i;
    }
    push(TokK::End);
    return out;
}
struct Clause { std::string field; TokK op; std::string sval; double nval=0; bool isNum=false; };
static bool parse_simple(const std::vector<Tok>& tks, std::vector<Clause>& out, std::vector<TokK>& ops){
    size_t i=0;
    auto peek=[&](size_t k=0)->const Tok&{ return tks[i+k]; };
    auto eat=[&](){ return tks[i++]; };
    auto parse_value=[&](std::string& sval,double& nval,bool& isNum)->bool{
        const auto& tk=peek();
        if(tk.k==TokK::String){ sval=tk.text; isNum=false; eat(); return true; }
        if(tk.k==TokK::Number){ sval=tk.text; nval=std::stod(sval); isNum=true; eat(); return true; }
        if(tk.k==TokK::Ident){  sval=tk.text; isNum=false; eat(); return true; }
        return false;
    };
    auto parse_clause=[&]()->bool{
        bool neg=false; if(peek().k==TokK::Not){ neg=true; eat(); }
        if(peek().k!=TokK::Ident) return false;
        Clause c{}; c.field = peek().text; eat();
        TokK op = peek().k;
        if(op!=TokK::Eq && op!=TokK::Ne && op!=TokK::Gt && op!=TokK::Lt && op!=TokK::Ge && op!=TokK::Le) return false;
        c.op = op; eat();
        if(!parse_value(c.sval,c.nval,c.isNum)) return false;
        if(neg){
            if(c.op==TokK::Eq) c.op=TokK::Ne;
            else if(c.op==TokK::Ne) c.op=TokK::Eq;
            else if(c.op==TokK::Gt) c.op=TokK::Le;
            else if(c.op==TokK::Ge) c.op=TokK::Lt;
            else if(c.op==TokK::Lt) c.op=TokK::Ge;
            else if(c.op==TokK::Le) c.op=TokK::Gt;
        }
        out.push_back(std::move(c));
        return true;
    };
    if(!parse_clause()) return false;
    while(peek().k==TokK::And || peek().k==TokK::Or){
        ops.push_back(peek().k); eat();
        if(!parse_clause()) return false;
    }
    return peek().k==TokK::End;
}
static bool cmp_clause(const Clause& c, xbase::DbArea& A){
    std::string fs; double fn=0; bool fnum_ok=false;
    try { fs = xfg::getFieldAsString(A, c.field); } catch(...) { fs=""; }
    try { fn = xfg::getFieldAsNumber(A, c.field); fnum_ok = std::isfinite(fn); } catch(...) { fnum_ok=false; }
    auto uptrim=[](std::string s){ while(!s.empty() && s.back()==' ') s.pop_back(); for(char& d: s) d=(char)std::toupper((unsigned char)d); return s; };
    std::string Ls = uptrim(fs);
    std::string Rs = uptrim(c.isNum ? std::to_string(c.nval) : c.sval);
    if(c.isNum && fnum_ok){
        double L = fn, R = c.nval;
        switch(c.op){ case TokK::Eq: return L==R; case TokK::Ne: return L!=R; case TokK::Gt: return L>R; case TokK::Ge: return L>=R; case TokK::Lt: return L<R; case TokK::Le: return L<=R; default: return false; }
    }
    int rel = 0; if(Ls<Rs) rel=-1; else if(Ls>Rs) rel=+1;
    switch(c.op){ case TokK::Eq: return rel==0; case TokK::Ne: return rel!=0; case TokK::Gt: return rel>0; case TokK::Ge: return rel>=0; case TokK::Lt: return rel<0; case TokK::Le: return rel<=0; default: return false; }
}
static bool eval_chain(const std::vector<Clause>& cs, const std::vector<TokK>& ops, xbase::DbArea& A){
    bool acc = cmp_clause(cs[0], A);
    for(size_t i=0;i<ops.size();++i){
        bool rhs = cmp_clause(cs[i+1], A);
        if(ops[i]==TokK::And) acc = acc && rhs;
        else                  acc = acc || rhs;
    }
    return acc;
}
static bool where_match(xbase::DbArea& A, const std::string& whereRaw){
    if(whereRaw.empty()) return true;
    auto norm = sqlnorm::sql_to_dottalk_where(whereRaw);
    auto tks = lex(norm);
    std::vector<Clause> cs; std::vector<TokK> ops;
    if(!parse_simple(tks, cs, ops)) return false;
    return eval_chain(cs, ops, A);
}
// The first field named in WHERE that the table does not have, or "". cmp_clause
// reads a missing field as empty text, so WHERE GPX < 1 used to match every row.
static std::string unknown_field(const xbase::DbArea& A, const std::string& whereRaw){
    std::vector<Clause> cs; std::vector<TokK> ops;
    if(whereRaw.empty() || !parse_simple(lex(sqlnorm::sql_to_dottalk_where(whereRaw)), cs, ops)) return {};
    for(const auto& c: cs) if(xfg::resolve_field_index_std(A, c.field) < 0) return c.field;
    return {};
}
} // namespace sqlmini

static inline std::string dt_trim(std::string s){
    auto sp=[](unsigned char c){ return c==' '||c=='\t'||c=='\r'||c=='\n'; };
    while(!s.empty() && sp((unsigned char)s.front())) s.erase(s.begin());
    while(!s.empty() && sp((unsigned char)s.back()))  s.pop_back();
    return s;
}
static inline std::string up(std::string s){ for(char& c: s) c=(char)std::toupper((unsigned char)c); return s; }

struct Assign { std::string field; std::string value; };

static bool parse_set_list(const std::string& src, std::vector<Assign>& out){
    size_t i=0, n=src.size();
    auto ws=[&]{ while(i<n && isspace((unsigned char)src[i])) ++i; };
    auto ident=[&]()->std::string{
        ws(); size_t j=i;
        if(!(std::isalpha((unsigned char)src[j])||src[j]=='_')) return {};
        ++j; while(j<n && (std::isalnum((unsigned char)src[j])||src[j]=='_')) ++j;
        std::string id=src.substr(i,j-i); i=j; return up(id);
    };
    auto value=[&]()->std::string{
        ws();
        if(i<n && (src[i]=='\''||src[i]=='"')){
            char q=src[i++]; std::string out;
            while(i<n){ char c=src[i++]; if(c==q){ if(i<n && src[i]==q){ out.push_back(q); ++i; continue; } break; } out.push_back(c); }
            return out;
        }
        size_t j=i; while(j<n && !isspace((unsigned char)src[j]) && src[j]!=',') ++j;
        std::string v = src.substr(i, j-i); i=j; return v;
    };
    for(;;){
        std::string f=ident(); if(f.empty()) return false;
        ws(); if(i>=n || src[i]!='=') return false; ++i;
        std::string v=value();
        out.push_back({f,v});
        ws(); if(i<n && src[i]==','){ ++i; continue; }
        break;
    }
    return true;
}

static void print_update_usage_contract()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SqlUpdateUsageText);
}

static bool update_usage_contract(std::string tok)
{
    std::transform(tok.begin(), tok.end(), tok.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return tok == "USAGE" || tok == "HELP" || tok == "?";
}
void cmd_SQL_UPDATE(xbase::DbArea& A, std::istringstream& iss){
    // UPDATE_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = iss.tellg();
        std::string usage_tok;
        if (iss >> usage_tok) {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }

            if (update_usage_contract(usage_tok)) {
                print_update_usage_contract();
                return;
            }
        } else {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }
        }
    }

    if(!A.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SqlDmlNoFile);
        return;
    }

    std::string rest; std::getline(iss, rest); rest = dt_trim(rest);
    if(rest.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SqlUpdateSyntax);
        return;
    }

    std::string setPart = rest, wherePart;
    auto U = up(rest);
    auto wpos = U.find("WHERE ");
    if(wpos!=std::string::npos){ setPart = dt_trim(rest.substr(0,wpos)); wherePart = dt_trim(rest.substr(wpos+6)); }

    if(up(setPart).rfind("SET ",0)!=0) {
        cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlUpdateExpectedSet);
        return;
    }
    setPart = dt_trim(setPart.substr(4));

    std::vector<Assign> assigns;
    if(!parse_set_list(setPart, assigns)) {
        cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlUpdateBadSet);
        return;
    }

    auto defs = A.fields();
    auto idx_of = [&](const std::string& upname)->int{
        for(size_t f=0; f<defs.size(); ++f){
            std::string t=defs[f].name; for(char& c: t) c=(char)std::toupper((unsigned char)c);
            if(t==upname) return int(f)+1;
        }
        return -1;
    };

    // GATE ONCE, BEFORE THE SCAN. The assignments and their resolved field
    // indices are the same for every matching record, so asking per record
    // would buy nothing -- and asking INSIDE the loop would mean the first
    // record was already written before the second one refused. A refusal here
    // costs nothing because nothing has been touched yet. (AIF-156)
    {
        std::vector<std::pair<int,std::string>> writes;
        writes.reserve(assigns.size());
        for(const auto& a: assigns){
            int idx = idx_of(a.field);
            if(idx<0) {
                cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlDmlUnknownField,
                    {{"field", a.field}});
                return;
            }
            writes.emplace_back(idx, a.value);
        }
        std::string gate_err;
        if(!xbase::cli::gateFieldWrites(A, writes, &gate_err, nullptr)){
            cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlDmlDetail,
                {{"detail", gate_err}});
            return;
        }
    }

    if(const std::string bad = sqlmini::unknown_field(A, wherePart); !bad.empty()){
        cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlUpdateWhereField, {{"field", bad}});
        return;
    }

    // FIND THE ROWS FIRST, THEN WRITE (DQ-0149 K3 second part). The rows the
    // WHERE picks are checked as one write against the keys -- two of them set
    // to the same key, or one set to a key another row holds, refuses the whole
    // UPDATE before any row is written.
    long long touched=0, scanned=0;
    std::vector<std::uint64_t> hits;
    if(A.top() && A.readCurrent()){
        do{
            ++scanned;
            if(A.isDeleted()) continue;
            if(!sqlmini::where_match(A, wherePart)) continue;
            hits.push_back(A.recno64());
        }while(A.skip(+1) && A.readCurrent());
    }
    std::vector<std::pair<int,std::string>> writes;
    for(const auto& a: assigns) writes.emplace_back(idx_of(a.field), a.value);
    std::vector<dottalk::keys::KeyChange> key_changes;
    {
        const dottalk::keys::RowValues row = dottalk::keys::user_row(A, writes);
        std::vector<dottalk::keys::RowWrite> rw;
        for(const auto r: hits){ dottalk::keys::RowWrite w; w.recno = r; w.row = row; rw.push_back(std::move(w)); }
        dottalk::keys::KeyRefusal refusal;
        std::string kerr;
        if(!dottalk::keys::check_writes(A, rw, key_changes, refusal, kerr)){
            if (kerr.empty()) {
                cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlDmlDetail,
                    {{"detail", refusal.message()}});
            } else {
                cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlDmlKeyCheck,
                    {{"detail", kerr}});
            }
            return;
        }
    }
    for(const auto r: hits){
        if(!A.gotoRec64(r) || !A.readCurrent()) {
            cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlUpdateRead,
                {{"recno", std::to_string(r)}});
            return;
        }
        for(const auto& a: assigns){
            int idx = idx_of(a.field);
            if(idx<0) {
                cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlDmlUnknownField,
                    {{"field", a.field}});
                return;
            }
            A.set(idx, a.value);
        }
        if(!A.writeCurrent()) {
            cli::cmdout::print_prefixed_message("UPDATE", dottalk::helpdata::MessageId::SqlUpdateWrite,
                {{"recno", std::to_string(A.recno())}});
            return;
        }
        ++touched;
    }
    dottalk::keys::index_after_write(A, key_changes);
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SqlUpdateCount,
        {{"count", std::to_string(touched)}, {"scanned", std::to_string(scanned)}});
}



