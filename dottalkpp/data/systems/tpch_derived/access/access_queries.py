"""The 22 TPC-H-derived queries hand-ported to Microsoft Access (ACE) SQL.

Same meaning and same output columns, in the same order, as the bundle's queries; only the spelling
Access needs changes. Each entry: (number, list of changes made, Access SQL).

Access SQL rules used here (ACE over ODBC):
  - several JOINs need nested parentheses: FROM ((a INNER JOIN b ON ..) INNER JOIN c ON ..);
  - no CASE: IIF(cond, a, b);  no EXTRACT: Year();  no DATE 'x' / INTERVAL: #yyyy-mm-dd# and DateAdd;
  - no LIMIT: TOP n (note: TOP keeps every row tied with the n-th row);
  - no COUNT(DISTINCT x): count rows of a SELECT DISTINCT derived table;
  - no WITH: the CTE body is written out where it is used;
  - an ORDER BY on the alias of an aggregate in a GROUP BY query is read as a parameter
    ("too few parameters"), so ORDER BY repeats the expression;
  - SUBSTRING -> Mid();  ODBC uses the ANSI-92 wildcards % and _ for LIKE.
Data is TPC-H-derived (DuckDB dbgen); results are NOT TPC-H benchmark results.
"""

REV = "l.l_extendedprice * (1 - l.l_discount)"

PORTS = [
    (1, ["#date# + DateAdd for DATE - INTERVAL"],
     "SELECT l_returnflag, l_linestatus, SUM(l_quantity) AS sum_qty, SUM(l_extendedprice) AS sum_base_price, "
     "SUM(l_extendedprice * (1 - l_discount)) AS sum_disc_price, "
     "SUM(l_extendedprice * (1 - l_discount) * (1 + l_tax)) AS sum_charge, AVG(l_quantity) AS avg_qty, "
     "AVG(l_extendedprice) AS avg_price, AVG(l_discount) AS avg_disc, COUNT(*) AS count_order "
     "FROM lineitem WHERE l_shipdate <= DateAdd('d', -90, #1998-12-01#) GROUP BY l_returnflag, l_linestatus "
     "ORDER BY l_returnflag, l_linestatus"),
    (2, ["nested-parenthesis joins", "TOP 100 for LIMIT 100"],
     "SELECT TOP 100 s.s_acctbal, s.s_name, n.n_name, p.p_partkey, p.p_mfgr, s.s_address, s.s_phone, s.s_comment "
     "FROM (((part AS p INNER JOIN partsupp AS ps ON p.p_partkey = ps.ps_partkey) "
     "INNER JOIN supplier AS s ON s.s_suppkey = ps.ps_suppkey) INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey) "
     "INNER JOIN region AS r ON n.n_regionkey = r.r_regionkey "
     "WHERE p.p_size = 15 AND p.p_type LIKE '%BRASS' AND r.r_name = 'EUROPE' AND ps.ps_supplycost = "
     "(SELECT MIN(ps2.ps_supplycost) FROM ((partsupp AS ps2 INNER JOIN supplier AS s2 ON s2.s_suppkey = ps2.ps_suppkey) "
     "INNER JOIN nation AS n2 ON s2.s_nationkey = n2.n_nationkey) INNER JOIN region AS r2 ON n2.n_regionkey = r2.r_regionkey "
     "WHERE p.p_partkey = ps2.ps_partkey AND r2.r_name = 'EUROPE') "
     "ORDER BY s.s_acctbal DESC, n.n_name, s.s_name, p.p_partkey"),
    (3, ["nested-parenthesis joins", "#date#", "TOP 10", "ORDER BY repeats SUM expression"],
     f"SELECT TOP 10 l.l_orderkey, SUM({REV}) AS revenue, o.o_orderdate, o.o_shippriority "
     "FROM (customer AS c INNER JOIN orders AS o ON c.c_custkey = o.o_custkey) "
     "INNER JOIN lineitem AS l ON l.l_orderkey = o.o_orderkey "
     "WHERE c.c_mktsegment = 'BUILDING' AND o.o_orderdate < #1995-03-15# AND l.l_shipdate > #1995-03-15# "
     f"GROUP BY l.l_orderkey, o.o_orderdate, o.o_shippriority ORDER BY SUM({REV}) DESC, o.o_orderdate"),
    (4, ["#date# + DateAdd('m', 3, ..)"],
     "SELECT o.o_orderpriority, COUNT(*) AS order_count FROM orders AS o "
     "WHERE o.o_orderdate >= #1993-07-01# AND o.o_orderdate < DateAdd('m', 3, #1993-07-01#) AND EXISTS "
     "(SELECT l.l_orderkey FROM lineitem AS l WHERE l.l_orderkey = o.o_orderkey AND l.l_commitdate < l.l_receiptdate) "
     "GROUP BY o.o_orderpriority ORDER BY o.o_orderpriority"),
    (5, ["nested-parenthesis joins", "#date# + DateAdd('yyyy', 1, ..)", "ORDER BY repeats SUM expression"],
     f"SELECT n.n_name, SUM({REV}) AS revenue FROM ((((customer AS c "
     "INNER JOIN orders AS o ON c.c_custkey = o.o_custkey) INNER JOIN lineitem AS l ON l.l_orderkey = o.o_orderkey) "
     "INNER JOIN supplier AS s ON l.l_suppkey = s.s_suppkey) INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey) "
     "INNER JOIN region AS r ON n.n_regionkey = r.r_regionkey "
     "WHERE c.c_nationkey = s.s_nationkey AND r.r_name = 'ASIA' "
     "AND o.o_orderdate >= #1994-01-01# AND o.o_orderdate < DateAdd('yyyy', 1, #1994-01-01#) "
     f"GROUP BY n.n_name ORDER BY SUM({REV}) DESC"),
    (6, ["#date# + DateAdd"],
     "SELECT SUM(l_extendedprice * l_discount) AS revenue FROM lineitem WHERE l_shipdate >= #1994-01-01# "
     "AND l_shipdate < DateAdd('yyyy', 1, #1994-01-01#) AND l_discount BETWEEN 0.06 - 0.01 AND 0.06 + 0.01 "
     "AND l_quantity < 24"),
    (7, ["nested-parenthesis joins", "Year() for EXTRACT", "#date#"],
     "SELECT supp_nation, cust_nation, l_year, SUM(volume) AS revenue FROM (SELECT n1.n_name AS supp_nation, "
     f"n2.n_name AS cust_nation, Year(l.l_shipdate) AS l_year, {REV} AS volume "
     "FROM ((((supplier AS s INNER JOIN lineitem AS l ON s.s_suppkey = l.l_suppkey) "
     "INNER JOIN orders AS o ON o.o_orderkey = l.l_orderkey) INNER JOIN customer AS c ON c.c_custkey = o.o_custkey) "
     "INNER JOIN nation AS n1 ON s.s_nationkey = n1.n_nationkey) INNER JOIN nation AS n2 ON c.c_nationkey = n2.n_nationkey "
     "WHERE ((n1.n_name = 'FRANCE' AND n2.n_name = 'GERMANY') OR (n1.n_name = 'GERMANY' AND n2.n_name = 'FRANCE')) "
     "AND l.l_shipdate >= #1995-01-01# AND l.l_shipdate <= #1996-12-31#) AS shipping "
     "GROUP BY supp_nation, cust_nation, l_year ORDER BY supp_nation, cust_nation, l_year"),
    (8, ["nested-parenthesis joins", "IIF for CASE", "Year()", "#date#"],
     "SELECT o_year, SUM(IIF(nation = 'BRAZIL', volume, 0)) / SUM(volume) AS mkt_share FROM "
     f"(SELECT Year(o.o_orderdate) AS o_year, {REV} AS volume, n2.n_name AS nation "
     "FROM ((((((part AS p INNER JOIN lineitem AS l ON p.p_partkey = l.l_partkey) "
     "INNER JOIN supplier AS s ON s.s_suppkey = l.l_suppkey) INNER JOIN orders AS o ON l.l_orderkey = o.o_orderkey) "
     "INNER JOIN customer AS c ON o.o_custkey = c.c_custkey) INNER JOIN nation AS n1 ON c.c_nationkey = n1.n_nationkey) "
     "INNER JOIN region AS r ON n1.n_regionkey = r.r_regionkey) INNER JOIN nation AS n2 ON s.s_nationkey = n2.n_nationkey "
     "WHERE r.r_name = 'AMERICA' AND o.o_orderdate >= #1995-01-01# AND o.o_orderdate <= #1996-12-31# "
     "AND p.p_type = 'ECONOMY ANODIZED STEEL') AS all_nations GROUP BY o_year ORDER BY o_year"),
    (9, ["nested-parenthesis joins (two-condition ON in parentheses)", "Year()"],
     "SELECT nation, o_year, SUM(amount) AS sum_profit FROM (SELECT n.n_name AS nation, Year(o.o_orderdate) AS o_year, "
     f"{REV} - ps.ps_supplycost * l.l_quantity AS amount "
     "FROM ((((part AS p INNER JOIN lineitem AS l ON p.p_partkey = l.l_partkey) "
     "INNER JOIN supplier AS s ON s.s_suppkey = l.l_suppkey) "
     "INNER JOIN partsupp AS ps ON (ps.ps_suppkey = l.l_suppkey AND ps.ps_partkey = l.l_partkey)) "
     "INNER JOIN orders AS o ON o.o_orderkey = l.l_orderkey) INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey "
     "WHERE p.p_name LIKE '%green%') AS profit GROUP BY nation, o_year ORDER BY nation, o_year DESC"),
    (10, ["nested-parenthesis joins", "#date# + DateAdd('m', 3, ..)", "TOP 20", "ORDER BY repeats SUM expression"],
     f"SELECT TOP 20 c.c_custkey, c.c_name, SUM({REV}) AS revenue, c.c_acctbal, n.n_name, "
     "c.c_address, c.c_phone, c.c_comment FROM ((customer AS c INNER JOIN orders AS o ON c.c_custkey = o.o_custkey) "
     "INNER JOIN lineitem AS l ON l.l_orderkey = o.o_orderkey) INNER JOIN nation AS n ON c.c_nationkey = n.n_nationkey "
     "WHERE o.o_orderdate >= #1993-10-01# AND o.o_orderdate < DateAdd('m', 3, #1993-10-01#) AND l.l_returnflag = 'R' "
     "GROUP BY c.c_custkey, c.c_name, c.c_acctbal, c.c_phone, n.n_name, c.c_address, c.c_comment "
     f"ORDER BY SUM({REV}) DESC"),
    (11, ["nested-parenthesis joins", "alias [value] bracketed (reserved word)", "ORDER BY repeats SUM expression"],
     "SELECT ps.ps_partkey, SUM(ps.ps_supplycost * ps.ps_availqty) AS [value] FROM (partsupp AS ps "
     "INNER JOIN supplier AS s ON ps.ps_suppkey = s.s_suppkey) INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey "
     "WHERE n.n_name = 'GERMANY' GROUP BY ps.ps_partkey HAVING SUM(ps.ps_supplycost * ps.ps_availqty) > "
     "(SELECT SUM(ps2.ps_supplycost * ps2.ps_availqty) * 0.0001 FROM (partsupp AS ps2 "
     "INNER JOIN supplier AS s2 ON ps2.ps_suppkey = s2.s_suppkey) INNER JOIN nation AS n2 ON s2.s_nationkey = n2.n_nationkey "
     "WHERE n2.n_name = 'GERMANY') ORDER BY SUM(ps.ps_supplycost * ps.ps_availqty) DESC"),
    (12, ["IIF for CASE", "#date# + DateAdd"],
     "SELECT l.l_shipmode, SUM(IIF(o.o_orderpriority = '1-URGENT' OR o.o_orderpriority = '2-HIGH', 1, 0)) "
     "AS high_line_count, SUM(IIF(o.o_orderpriority <> '1-URGENT' AND o.o_orderpriority <> '2-HIGH', 1, 0)) "
     "AS low_line_count FROM orders AS o INNER JOIN lineitem AS l ON o.o_orderkey = l.l_orderkey "
     "WHERE l.l_shipmode IN ('MAIL', 'SHIP') AND l.l_commitdate < l.l_receiptdate "
     "AND l.l_shipdate < l.l_commitdate AND l.l_receiptdate >= #1994-01-01# "
     "AND l.l_receiptdate < DateAdd('yyyy', 1, #1994-01-01#) GROUP BY l.l_shipmode ORDER BY l.l_shipmode"),
    (13, ["LEFT JOIN ON filter moved into a derived table of orders (Access refuses a non-join term in an outer ON)",
          "ORDER BY repeats COUNT(*)"],
     "SELECT c_count, COUNT(*) AS custdist FROM (SELECT c.c_custkey, COUNT(o.o_orderkey) AS c_count FROM customer AS c "
     "LEFT JOIN (SELECT o_custkey, o_orderkey FROM orders WHERE o_comment NOT LIKE '%special%requests%') AS o "
     "ON c.c_custkey = o.o_custkey GROUP BY c.c_custkey) AS c_orders GROUP BY c_count "
     "ORDER BY COUNT(*) DESC, c_count DESC"),
    (14, ["IIF for CASE", "#date# + DateAdd('m', 1, ..)"],
     f"SELECT 100.00 * SUM(IIF(p.p_type LIKE 'PROMO%', {REV}, 0)) / SUM({REV}) AS promo_revenue "
     "FROM lineitem AS l INNER JOIN part AS p ON l.l_partkey = p.p_partkey "
     "WHERE l.l_shipdate >= #1995-09-01# AND l.l_shipdate < DateAdd('m', 1, #1995-09-01#)"),
    (15, ["WITH revenue0 written out twice as derived tables", "#date#"],
     "SELECT s.s_suppkey, s.s_name, s.s_address, s.s_phone, r.total_revenue FROM supplier AS s "
     "INNER JOIN (SELECT l_suppkey AS supplier_no, SUM(l_extendedprice * (1 - l_discount)) AS total_revenue "
     "FROM lineitem WHERE l_shipdate >= #1996-01-01# AND l_shipdate < #1996-04-01# GROUP BY l_suppkey) AS r "
     "ON s.s_suppkey = r.supplier_no "
     "WHERE r.total_revenue = (SELECT MAX(r2.total_revenue) FROM (SELECT l_suppkey, "
     "SUM(l_extendedprice * (1 - l_discount)) AS total_revenue FROM lineitem WHERE l_shipdate >= #1996-01-01# "
     "AND l_shipdate < #1996-04-01# GROUP BY l_suppkey) AS r2) ORDER BY s.s_suppkey"),
    (16, ["COUNT(DISTINCT) -> COUNT(*) over a SELECT DISTINCT derived table", "ORDER BY repeats COUNT(*)"],
     "SELECT p_brand, p_type, p_size, COUNT(*) AS supplier_cnt FROM (SELECT DISTINCT p.p_brand, p.p_type, p.p_size, "
     "ps.ps_suppkey FROM partsupp AS ps INNER JOIN part AS p ON p.p_partkey = ps.ps_partkey "
     "WHERE p.p_brand <> 'Brand#45' AND p.p_type NOT LIKE 'MEDIUM POLISHED%' AND p.p_size IN (49, 14, 23, 45, 19, 3, 36, 9) "
     "AND ps.ps_suppkey NOT IN (SELECT s_suppkey FROM supplier WHERE s_comment LIKE '%Customer%Complaints%')) AS d "
     "GROUP BY p_brand, p_type, p_size ORDER BY COUNT(*) DESC, p_brand, p_type, p_size"),
    (17, ["INNER JOIN spelled out"],
     "SELECT SUM(l.l_extendedprice) / 7.0 AS avg_yearly FROM lineitem AS l INNER JOIN part AS p ON p.p_partkey = l.l_partkey "
     "WHERE p.p_brand = 'Brand#23' AND p.p_container = 'MED BOX' AND l.l_quantity < "
     "(SELECT 0.2 * AVG(l2.l_quantity) FROM lineitem AS l2 WHERE l2.l_partkey = p.p_partkey)"),
    (18, ["nested-parenthesis joins", "TOP 100"],
     "SELECT TOP 100 c.c_name, c.c_custkey, o.o_orderkey, o.o_orderdate, o.o_totalprice, SUM(l.l_quantity) AS sum_qty "
     "FROM (customer AS c INNER JOIN orders AS o ON c.c_custkey = o.o_custkey) "
     "INNER JOIN lineitem AS l ON o.o_orderkey = l.l_orderkey "
     "WHERE o.o_orderkey IN (SELECT l_orderkey FROM lineitem GROUP BY l_orderkey HAVING SUM(l_quantity) > 300) "
     "GROUP BY c.c_name, c.c_custkey, o.o_orderkey, o.o_orderdate, o.o_totalprice "
     "ORDER BY o.o_totalprice DESC, o.o_orderdate"),
    (19, ["INNER JOIN spelled out"],
     f"SELECT SUM({REV}) AS revenue FROM lineitem AS l INNER JOIN part AS p ON p.p_partkey = l.l_partkey "
     "WHERE (p.p_brand = 'Brand#12' AND p.p_container IN ('SM CASE', 'SM BOX', 'SM PACK', 'SM PKG') "
     "AND l.l_quantity BETWEEN 1 AND 11 AND p.p_size BETWEEN 1 AND 5 AND l.l_shipmode IN ('AIR', 'AIR REG') "
     "AND l.l_shipinstruct = 'DELIVER IN PERSON') "
     "OR (p.p_brand = 'Brand#23' AND p.p_container IN ('MED BAG', 'MED BOX', 'MED PKG', 'MED PACK') "
     "AND l.l_quantity BETWEEN 10 AND 20 AND p.p_size BETWEEN 1 AND 10 AND l.l_shipmode IN ('AIR', 'AIR REG') "
     "AND l.l_shipinstruct = 'DELIVER IN PERSON') "
     "OR (p.p_brand = 'Brand#34' AND p.p_container IN ('LG CASE', 'LG BOX', 'LG PACK', 'LG PKG') "
     "AND l.l_quantity BETWEEN 20 AND 30 AND p.p_size BETWEEN 1 AND 15 AND l.l_shipmode IN ('AIR', 'AIR REG') "
     "AND l.l_shipinstruct = 'DELIVER IN PERSON')"),
    (20, ["INNER JOIN spelled out", "#date#"],
     "SELECT s.s_name, s.s_address FROM supplier AS s INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey "
     "WHERE s.s_suppkey IN (SELECT ps.ps_suppkey FROM partsupp AS ps WHERE ps.ps_partkey IN "
     "(SELECT p_partkey FROM part WHERE p_name LIKE 'forest%') AND ps.ps_availqty > "
     "(SELECT 0.5 * SUM(l.l_quantity) FROM lineitem AS l WHERE l.l_partkey = ps.ps_partkey "
     "AND l.l_suppkey = ps.ps_suppkey AND l.l_shipdate >= #1994-01-01# AND l.l_shipdate < #1995-01-01#)) "
     "AND n.n_name = 'CANADA' ORDER BY s.s_name"),
    (21, ["nested-parenthesis joins", "TOP 100", "ORDER BY repeats COUNT(*)"],
     "SELECT TOP 100 s.s_name, COUNT(*) AS numwait FROM ((supplier AS s INNER JOIN lineitem AS l1 ON s.s_suppkey = l1.l_suppkey) "
     "INNER JOIN orders AS o ON o.o_orderkey = l1.l_orderkey) INNER JOIN nation AS n ON s.s_nationkey = n.n_nationkey "
     "WHERE o.o_orderstatus = 'F' AND l1.l_receiptdate > l1.l_commitdate AND EXISTS "
     "(SELECT l2.l_orderkey FROM lineitem AS l2 WHERE l2.l_orderkey = l1.l_orderkey AND l2.l_suppkey <> l1.l_suppkey) "
     "AND NOT EXISTS (SELECT l3.l_orderkey FROM lineitem AS l3 WHERE l3.l_orderkey = l1.l_orderkey "
     "AND l3.l_suppkey <> l1.l_suppkey AND l3.l_receiptdate > l3.l_commitdate) AND n.n_name = 'SAUDI ARABIA' "
     "GROUP BY s.s_name ORDER BY COUNT(*) DESC, s.s_name"),
    (22, ["Mid() for SUBSTRING"],
     "SELECT cntrycode, COUNT(*) AS numcust, SUM(c_acctbal) AS totacctbal FROM (SELECT Mid(c.c_phone, 1, 2) AS cntrycode, "
     "c.c_acctbal FROM customer AS c WHERE Mid(c.c_phone, 1, 2) IN ('13', '31', '23', '29', '30', '18', '17') "
     "AND c.c_acctbal > (SELECT AVG(c2.c_acctbal) FROM customer AS c2 WHERE c2.c_acctbal > 0.00 "
     "AND Mid(c2.c_phone, 1, 2) IN ('13', '31', '23', '29', '30', '18', '17')) AND NOT EXISTS "
     "(SELECT o.o_orderkey FROM orders AS o WHERE o.o_custkey = c.c_custkey)) AS custsale "
     "GROUP BY cntrycode ORDER BY cntrycode"),
]

# Tier T: TUNED rewrites for speed only (owner request 2026-12-14). Same meaning, same answers; reported
# apart from A/B and never counted as as-written or ported.
TUNED = [
    (18, ["IN (SELECT .. GROUP BY .. HAVING) -> INNER JOIN to that grouped derived table"],
     "SELECT TOP 100 c.c_name, c.c_custkey, o.o_orderkey, o.o_orderdate, o.o_totalprice, SUM(l.l_quantity) AS sum_qty "
     "FROM ((customer AS c INNER JOIN orders AS o ON c.c_custkey = o.o_custkey) "
     "INNER JOIN (SELECT l_orderkey AS big_orderkey FROM lineitem GROUP BY l_orderkey HAVING SUM(l_quantity) > 300) AS big "
     "ON o.o_orderkey = big.big_orderkey) "
     "INNER JOIN lineitem AS l ON o.o_orderkey = l.l_orderkey "
     "GROUP BY c.c_name, c.c_custkey, o.o_orderkey, o.o_orderdate, o.o_totalprice "
     "ORDER BY o.o_totalprice DESC, o.o_orderdate"),
    (19, ["factors common to all three OR blocks (shipmode, shipinstruct, brand IN the three) pulled in front as ANDs"],
     f"SELECT SUM({REV}) AS revenue FROM lineitem AS l INNER JOIN part AS p ON p.p_partkey = l.l_partkey "
     "WHERE l.l_shipmode IN ('AIR', 'AIR REG') AND l.l_shipinstruct = 'DELIVER IN PERSON' "
     "AND p.p_brand IN ('Brand#12', 'Brand#23', 'Brand#34') AND ("
     "(p.p_brand = 'Brand#12' AND p.p_container IN ('SM CASE', 'SM BOX', 'SM PACK', 'SM PKG') "
     "AND l.l_quantity BETWEEN 1 AND 11 AND p.p_size BETWEEN 1 AND 5) "
     "OR (p.p_brand = 'Brand#23' AND p.p_container IN ('MED BAG', 'MED BOX', 'MED PKG', 'MED PACK') "
     "AND l.l_quantity BETWEEN 10 AND 20 AND p.p_size BETWEEN 1 AND 10) "
     "OR (p.p_brand = 'Brand#34' AND p.p_container IN ('LG CASE', 'LG BOX', 'LG PACK', 'LG PKG') "
     "AND l.l_quantity BETWEEN 20 AND 30 AND p.p_size BETWEEN 1 AND 15))"),
]
