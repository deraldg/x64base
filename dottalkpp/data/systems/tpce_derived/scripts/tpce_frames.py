"""The six read-only TPC-E transactions as SQL, written from the specification's frame descriptions.

Each transaction instance becomes several SELECT statements (one per frame step). Every statement
is written once and rendered twice: for the engine (SQLSEL) and for DuckDB (the oracle). The two
renderings differ only where the dialects do:

  ts('2005-01-03 09:00:00')  engine '20050103090000'          DuckDB TIMESTAMP '2005-01-03 09:00:00'
  tso(col)                   engine col (prints 14 digits)     DuckDB strftime(col, '%Y%m%d%H%M%S')
  bo(col)                    engine col (prints T/F)           DuckDB CASE WHEN col THEN 'T' ELSE 'F' END

The engine compares a T field correctly only with a 14-digit literal today; an ISO date-time
literal silently matches nothing (measured 2026-12-12, an E9 finding). Join predicates are
qualified so the engine turns comma joins into keyed joins. Every ORDER BY ending in LIMIT names
a unique tie-break (usually the trade id) so both sides cut at the same row; the specification
leaves those orders open, and a derived benchmark may close them.
"""
from __future__ import annotations

MIX = {  # specification mix (percent) of the six read-only transactions; renormalized when drawing
    "BV": ("Broker-Volume", 4.9), "CP": ("Customer-Position", 13.0), "MW": ("Market-Watch", 18.0),
    "SD": ("Security-Detail", 14.0), "TL": ("Trade-Lookup", 8.0), "TS": ("Trade-Status", 19.0),
}


class Dialect:
    def __init__(self, duck: bool):
        self.duck = duck

    def ts(self, s):
        if self.duck:
            return f"TIMESTAMP '{s}'"
        return "'" + s.replace("-", "").replace(" ", "").replace(":", "") + "'"

    def d(self, s):
        return f"DATE '{s}'"

    def tso(self, col):
        return f"strftime({col}, '%Y%m%d%H%M%S')" if self.duck else col

    def bo(self, col):
        return f"CASE WHEN {col} THEN 'T' ELSE 'F' END" if self.duck else col


def q(s):
    return "'" + str(s).replace("'", "''") + "'"


def ids(xs):
    return ", ".join(str(x) for x in xs)


def broker_volume(i, X):
    return [("", f"SELECT b.b_name, SUM(tr.tr_qty * tr.tr_bid_price) AS volume FROM trade_request tr, sector sc, "
                 f"industry ind, company co, broker b, security s WHERE tr.tr_b_id = b.b_id AND tr.tr_s_symb = s.s_symb "
                 f"AND s.s_co_id = co.co_id AND co.co_in_id = ind.in_id AND sc.sc_id = ind.in_sc_id "
                 f"AND b.b_name IN ({', '.join(q(n) for n in i['brokers'])}) AND sc.sc_name = {q(i['sector'])} "
                 f"GROUP BY b.b_name ORDER BY 2 DESC, 1")]


def customer_position(i, X):
    out = []
    if i.get("tax_id"):
        out.append(("tax", f"SELECT c_id FROM customer WHERE c_tax_id = {q(i['tax_id'])}"))
    c = i["cust_id"]
    out.append(("cust", "SELECT c_st_id, c_l_name, c_f_name, c_m_name, c_gndr, c_tier, c_dob, c_ad_id, c_ctry_1, "
                        "c_area_1, c_local_1, c_ext_1, c_ctry_2, c_area_2, c_local_2, c_ext_2, c_ctry_3, c_area_3, "
                        f"c_local_3, c_ext_3, c_email_1, c_email_2 FROM customer WHERE c_id = {c}"))
    out.append(("assets", "SELECT ca.ca_id, ca.ca_bal, COALESCE(SUM(hs.hs_qty * lt.lt_price), 0) AS assets "
                          "FROM customer_account ca LEFT OUTER JOIN holding_summary hs ON hs.hs_ca_id = ca.ca_id "
                          "LEFT OUTER JOIN last_trade lt ON lt.lt_s_symb = hs.hs_s_symb "
                          f"WHERE ca.ca_c_id = {c} GROUP BY ca.ca_id, ca.ca_bal ORDER BY 3, 1 LIMIT 10"))
    if i.get("get_history"):
        a = i["acct_id"]
        out.append(("history", f"SELECT t.t_id, t.t_s_symb, t.t_qty, st.st_name, {X.tso('th.th_dts')} "
                               f"FROM (SELECT t_id AS id FROM trade WHERE t_ca_id = {a} ORDER BY t_dts DESC, t_id DESC "
                               "LIMIT 10) AS t10, trade t, trade_history th, status_type st WHERE t.t_id = t10.id "
                               "AND th.th_t_id = t.t_id AND st.st_id = th.th_st_id "
                               "ORDER BY th.th_dts DESC, t.t_id DESC, st.st_name LIMIT 30"))
    return out


def market_watch(i, X):
    tail = (f"lt.lt_s_symb = {{s}} AND s.s_symb = {{s}} AND dm.dm_s_symb = {{s}} AND dm.dm_date = {X.d(i['start_day'])}")
    head = "SELECT SUM(lt.lt_price * s.s_num_out) AS new_cap, SUM(dm.dm_close * s.s_num_out) AS old_cap FROM "
    if i["by"] == "cust":
        return [("watch", head + "watch_list wl, watch_item wi, last_trade lt, security s, daily_market dm "
                 f"WHERE wl.wl_c_id = {i['cust_id']} AND wi.wi_wl_id = wl.wl_id AND " + tail.format(s="wi.wi_s_symb"))]
    if i["by"] == "acct":
        return [("acct", head + "holding_summary hs, last_trade lt, security s, daily_market dm "
                 f"WHERE hs.hs_ca_id = {i['acct_id']} AND " + tail.format(s="hs.hs_s_symb"))]
    return [("industry", head + "industry ind, company co, security s, last_trade lt, daily_market dm "
             f"WHERE ind.in_name = {q(i['industry'])} AND co.co_in_id = ind.in_id AND co.co_id BETWEEN "
             f"{i['co_lo']} AND {i['co_hi']} AND s.s_co_id = co.co_id AND lt.lt_s_symb = s.s_symb "
             f"AND dm.dm_s_symb = s.s_symb AND dm.dm_date = {X.d(i['start_day'])}")]


def security_detail(i, X):
    s = q(i["symbol"])
    co = f"(SELECT s_co_id FROM security WHERE s_symb = {s})"
    return [
        ("detail", "SELECT s.s_name, co.co_id, co.co_name, co.co_sp_rate, co.co_ceo, co.co_desc, co.co_open_date, "
                   "co.co_st_id, ca.ad_line1, ca.ad_line2, zca.zc_town, zca.zc_div, ca.ad_zc_code, ca.ad_ctry, "
                   "s.s_num_out, s.s_start_date, s.s_exch_date, s.s_pe, s.s_52wk_high, s.s_52wk_high_date, "
                   "s.s_52wk_low, s.s_52wk_low_date, s.s_dividend, s.s_yield, zea.zc_div, ea.ad_ctry, ea.ad_line1, "
                   "ea.ad_line2, zea.zc_town, ea.ad_zc_code, ex.ex_close, ex.ex_desc, ex.ex_name, ex.ex_num_symb, "
                   "ex.ex_open FROM security s, company co, address ca, address ea, zip_code zca, zip_code zea, "
                   f"exchange ex WHERE s.s_symb = {s} AND co.co_id = s.s_co_id AND ca.ad_id = co.co_ad_id "
                   "AND ex.ex_id = s.s_ex_id AND ea.ad_id = ex.ex_ad_id AND zca.zc_code = ca.ad_zc_code "
                   "AND zea.zc_code = ea.ad_zc_code"),
        ("competitors", "SELECT co.co_name, ind.in_name FROM company_competitor cp, company co, industry ind "
                        f"WHERE cp.cp_co_id = {co} AND co.co_id = cp.cp_comp_co_id AND ind.in_id = cp.cp_in_id "
                        "ORDER BY co.co_name, ind.in_name LIMIT 3"),
        ("financial", "SELECT fi_year, fi_qtr, fi_qtr_start_date, fi_revenue, fi_net_earn, fi_basic_eps, fi_dilut_eps, "
                      "fi_margin, fi_inventory, fi_assets, fi_liability, fi_out_basic, fi_out_dilut FROM financial "
                      f"WHERE fi_co_id = {co} ORDER BY fi_year, fi_qtr LIMIT 20"),
        ("daily", f"SELECT dm_date, dm_close, dm_high, dm_low, dm_vol FROM daily_market WHERE dm_s_symb = {s} "
                  f"AND dm_date >= {X.d(i['start_day'])} ORDER BY dm_date LIMIT {i['max_rows']}"),
        ("last", f"SELECT lt_price, lt_open_price, lt_vol FROM last_trade WHERE lt_s_symb = {s}"),
        ("news", f"SELECT {X.tso('ni.ni_dts')}, ni.ni_source, ni.ni_author, ni.ni_headline, ni.ni_summary "
                 f"FROM news_xref nx, news_item ni WHERE ni.ni_id = nx.nx_ni_id AND nx.nx_co_id = {co} "
                 "ORDER BY ni.ni_dts DESC, ni.ni_id LIMIT 2"),
    ]


def trade_lookup(i, X):
    f = i["frame"]
    if f == 1:
        L = ids(i["trade_ids"])
        return [("1trade", f"SELECT t.t_id, t.t_bid_price, t.t_exec_name, {X.bo('t.t_is_cash')}, {X.bo('tt.tt_is_mrkt')}, "
                           f"t.t_trade_price FROM trade t, trade_type tt WHERE t.t_id IN ({L}) AND tt.tt_id = t.t_tt_id"),
                ("1settle", f"SELECT se_t_id, se_amt, se_cash_due_date, se_cash_type FROM settlement WHERE se_t_id IN ({L})"),
                ("1cash", f"SELECT ct_t_id, ct_amt, {X.tso('ct_dts')}, ct_name FROM cash_transaction WHERE ct_t_id IN ({L})"),
                ("1hist", f"SELECT th_t_id, {X.tso('th_dts')}, th_st_id FROM trade_history WHERE th_t_id IN ({L})")]
    if f == 2:
        w = f"t_ca_id = {i['acct_id']} AND t_dts >= {X.ts(i['start'])} AND t_dts <= {X.ts(i['end'])}"
        sub = f"SELECT t_id FROM trade WHERE {w} ORDER BY t_dts, t_id LIMIT {i['max_trades']}"
        return [("2trade", f"SELECT t_bid_price, t_exec_name, {X.bo('t_is_cash')}, t_id, t_trade_price FROM trade "
                           f"WHERE {w} ORDER BY t_dts, t_id LIMIT {i['max_trades']}"),
                ("2settle", f"SELECT se_t_id, se_amt, se_cash_due_date, se_cash_type FROM settlement WHERE se_t_id IN ({sub})"),
                ("2hist", f"SELECT th_t_id, {X.tso('th_dts')}, th_st_id FROM trade_history WHERE th_t_id IN ({sub})")]
    if f == 3:
        w = f"t_s_symb = {q(i['symbol'])} AND t_dts >= {X.ts(i['start'])} AND t_dts <= {X.ts(i['end'])}"
        sub = f"SELECT t_id FROM trade WHERE {w} ORDER BY t_dts, t_id LIMIT {i['max_trades']}"
        return [("3trade", f"SELECT t_ca_id, t_exec_name, {X.bo('t_is_cash')}, t_trade_price, t_qty, {X.tso('t_dts')}, "
                           f"t_id, t_tt_id FROM trade WHERE {w} ORDER BY t_dts, t_id LIMIT {i['max_trades']}"),
                ("3hist", f"SELECT th_t_id, {X.tso('th_dts')}, th_st_id FROM trade_history WHERE th_t_id IN ({sub})")]
    first = (f"SELECT t_id FROM trade WHERE t_ca_id = {i['acct_id']} AND t_dts >= {X.ts(i['start'])} "
             "ORDER BY t_dts, t_id LIMIT 1")
    return [("4trade", first),
            ("4holding", "SELECT hh_h_t_id, hh_t_id, hh_before_qty, hh_after_qty FROM holding_history WHERE hh_h_t_id IN "
                         f"(SELECT hh_h_t_id FROM holding_history WHERE hh_t_id = ({first})) "
                         "ORDER BY hh_h_t_id, hh_t_id LIMIT 20")]


def trade_status(i, X):
    a = i["acct_id"]
    return [("trades", f"SELECT t.t_id, {X.tso('t.t_dts')}, st.st_name, tt.tt_name, t.t_s_symb, t.t_qty, t.t_exec_name, "
                       "t.t_chrg, s.s_name, ex.ex_name FROM trade t, status_type st, trade_type tt, security s, exchange ex "
                       f"WHERE t.t_ca_id = {a} AND st.st_id = t.t_st_id AND tt.tt_id = t.t_tt_id AND s.s_symb = t.t_s_symb "
                       "AND ex.ex_id = s.s_ex_id ORDER BY t.t_dts DESC, t.t_id DESC LIMIT 50"),
            ("names", "SELECT c.c_l_name, c.c_f_name, b.b_name FROM customer_account ca, customer c, broker b "
                      f"WHERE ca.ca_id = {a} AND c.c_id = ca.ca_c_id AND b.b_id = ca.ca_b_id")]


FRAMES = {"BV": broker_volume, "CP": customer_position, "MW": market_watch, "SD": security_detail,
          "TL": trade_lookup, "TS": trade_status}


def statements(txns):
    """(qid, title, expect, engine_sql, duckdb_sql) for every statement of every transaction."""
    E, D = Dialect(False), Dialect(True)
    for n, (code, inp) in enumerate(txns, 1):
        eng, duk = FRAMES[code](inp, E), FRAMES[code](inp, D)
        for k, ((part, esql), (_p, dsql)) in enumerate(zip(eng, duk), 1):
            qid = f"{code}{n:04d}.{k}"
            yield qid, f"{MIX[code][0]} {part}".strip(), "maybe", esql, dsql
