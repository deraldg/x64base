"""The Northwind conformance questions.

One question = one thing SQL engines should agree on. `sql` is the common wording. An engine
that cannot read it gets its own wording in `wording`, with the reason in `why`; that reason
is part of the lesson. {Order Details} stands for the table whose name has a space: quoted as
"Order Details" in every engine but x64base, where a table is a file named OrderDetails.

`differs` names an engine whose ANSWER is expected to differ from the answer key: the exact
difference, as the runner prints it, and why. The runner checks both, so an explanation cannot
outlive its reason, or hide a different mistake.

Questions marked "from" rebuild one of the 16 views or 7 procedures in Microsoft's script.
Four changes are made throughout: columns are listed instead of *, each table gets a short
alias, "in 1997" is written as >= 1997-01-01 and < 1998-01-01 (see N24 for why), and line
totals use exact decimals (LINE below; N08 keeps Microsoft's formula and shows the difference).
"""
from __future__ import annotations

from dataclasses import dataclass, field

# One order line: price * quantity * (1 - discount), rounded to a whole cent, half a cent up.
# The discount column is floating point (0.15 is stored as 0.1499999...), so it is first turned
# back into the two-decimal number it stands for. N08 asks what happens without that step.
LINE = "CAST(D.UnitPrice * D.Quantity * (1 - CAST(D.Discount AS DECIMAL(4,2))) AS DECIMAL(19,2))"
# SQLite computes in floating point, and so do x64base's sums, so for them the line is counted in
# whole cents first. Whole numbers and halves are exact in floating point, so the last ROUND is
# exact too. N27 asks what happens without that step (x64base is right there since DQ-0235 step 1).
LINE_CENTS = ("ROUND(ROUND(D.UnitPrice * 100, 0) * D.Quantity * (100 - ROUND(D.Discount * 100, 0)) / 100, 0) / 100")
# Microsoft's own formula, as its views have it: CONVERT(money, x / 100) * 100.
LINE_FLOAT = "CAST(D.UnitPrice * D.Quantity * (1 - D.Discount) / 100 AS DECIMAL(19,4)) * 100"
WHY_CENTS = "It computes in floating point, so the line is counted in whole cents to round it exactly."
WHY_CONCAT = "Joining text is || in the SQL standard; SQL Server and x64base use +."
WHY_ALIAS = "x64base cannot yet read D.UnitPrice inside SUM(...) when the query has only one table."
WHY_TOP = "SQL Server has no LIMIT; it writes TOP (n) after SELECT."


@dataclass
class Q:
    id: str
    title: str
    teaches: str
    sql: str
    source: str = ""
    ordered: bool = False                      # compare row order too
    wording: dict = field(default_factory=dict)
    why: dict = field(default_factory=dict)
    differs: dict = field(default_factory=dict)


def money(id, title, teaches, sql, **kw):
    """A question that uses LINE: SQLite and x64base count in cents, and x64base gets the
    one-table subtotal without its alias."""
    cents = sql.replace(LINE, LINE_CENTS)
    alias = _SUBTOTALS.replace(LINE, LINE_CENTS)
    x64 = cents.replace(alias, alias.replace(" AS D ", " ").replace("D.", ""))
    return Q(id, title, teaches, sql, wording={"sqlite": cents, "x64base": x64},
             why={"sqlite": WHY_CENTS, "x64base": WHY_CENTS + (f" {WHY_ALIAS}" if x64 != cents else "")}, **kw)


def concat(sql):
    return sql.replace("E.FirstName + ' ' + E.LastName", "E.FirstName || ' ' || E.LastName")


_INVOICES = (
    "SELECT O.ShipName, O.ShipCity, O.ShipRegion, O.CustomerID, C.CompanyName AS CustomerName, "
    "E.FirstName + ' ' + E.LastName AS Salesperson, O.OrderID, O.OrderDate, O.RequiredDate, O.ShippedDate, "
    "S.CompanyName AS ShipperName, D.ProductID, P.ProductName, D.UnitPrice, D.Quantity, D.Discount, "
    f"{LINE} AS ExtendedPrice, O.Freight "
    "FROM Orders AS O JOIN Customers AS C ON C.CustomerID = O.CustomerID "
    "JOIN Employees AS E ON E.EmployeeID = O.EmployeeID JOIN Shippers AS S ON S.ShipperID = O.ShipVia "
    "JOIN {Order Details} AS D ON D.OrderID = O.OrderID JOIN Products AS P ON P.ProductID = D.ProductID")

_SUBTOTALS = f"SELECT D.OrderID AS OrderID, SUM({LINE}) AS Subtotal FROM {{Order Details}} AS D GROUP BY D.OrderID"

_EXACT = f"SELECT D.OrderID, D.ProductID, {LINE} AS LinePrice FROM {{Order Details}} AS D"

_HALF = ("The discount is floating point, so a price that is exactly half a cent on paper lands a hair above "
         "or below it, and every difference is one cent.")
_ONE = "1 of 1 row(s) differ, first: "
_TOP10 = "SELECT ProductName, UnitPrice FROM Products ORDER BY UnitPrice DESC LIMIT 10"
_NULLS = "SELECT Region, CustomerID FROM Customers ORDER BY Region, CustomerID LIMIT 5"
_BERG = "first: B's Beverages, the key has Berglunds snabbk\u00f6p"

QUESTIONS = [
    Q("N01", "How many orders, order lines and products are there?",
      "A first check that every engine holds the same data",
      "SELECT COUNT(*) AS Orders, (SELECT COUNT(*) FROM {Order Details}) AS OrderLines, "
      "(SELECT COUNT(*) FROM Products) AS Products FROM Orders"),
    Q("N02", "Every customer and supplier, by city",
      "UNION joins two lists and removes duplicates",
      "SELECT City, CompanyName, ContactName, 'Customers' AS Relationship FROM Customers "
      "UNION SELECT City, CompanyName, ContactName, 'Suppliers' FROM Suppliers",
      source='view "Customer and Suppliers by City"'),
    Q("N03", "Products still sold, with their category",
      "INNER JOIN, and a yes/no column compared with 0",
      "SELECT P.ProductID, P.ProductName, P.SupplierID, P.CategoryID, P.QuantityPerUnit, P.UnitPrice, "
      "P.UnitsInStock, P.UnitsOnOrder, P.ReorderLevel, P.Discontinued, C.CategoryName "
      "FROM Products AS P JOIN Categories AS C ON C.CategoryID = P.CategoryID WHERE P.Discontinued = 0",
      source='views "Alphabetical list of products", "Current Product List" and "Products by Category"'),
    Q("N04", "Every order with its customer's address",
      "830 rows of dates, money, accented text and missing regions",
      "SELECT O.OrderID, O.CustomerID, O.EmployeeID, O.OrderDate, O.RequiredDate, O.ShippedDate, O.ShipVia, "
      "O.Freight, O.ShipName, O.ShipAddress, O.ShipCity, O.ShipRegion, O.ShipPostalCode, O.ShipCountry, "
      "C.CompanyName, C.Address, C.City, C.Region, C.PostalCode, C.Country "
      "FROM Customers AS C JOIN Orders AS O ON C.CustomerID = O.CustomerID",
      source='view "Orders Qry"'),
    Q("N05", "Products that cost more than the average",
      "A subquery that returns one value",
      "SELECT ProductName, UnitPrice FROM Products WHERE UnitPrice > (SELECT AVG(UnitPrice) FROM Products)",
      source='view "Products Above Average Price"'),
    Q("N06", "Customers who ordered in 1997",
      "RIGHT JOIN and DISTINCT",
      "SELECT DISTINCT C.CustomerID, C.CompanyName, C.City, C.Country "
      "FROM Customers AS C RIGHT JOIN Orders AS O ON C.CustomerID = O.CustomerID "
      "WHERE O.OrderDate >= '1997-01-01' AND O.OrderDate < '1998-01-01'",
      source='view "Quarterly Orders"'),
    Q("N07", "The full invoice list",
      "A six-table join, joined text and rounded money, 2,155 rows", _INVOICES,
      source="view Invoices",
      wording={"sqlite": concat(_INVOICES).replace(LINE, LINE_CENTS), "x64base": _INVOICES.replace(LINE, LINE_CENTS),
               "duckdb": concat(_INVOICES), "postgres": concat(_INVOICES)},
      why={"sqlite": f"{WHY_CONCAT} {WHY_CENTS}", "x64base": WHY_CENTS, "duckdb": WHY_CONCAT,
           "postgres": WHY_CONCAT}),
    Q("N08", "Every order line, priced with Microsoft's own formula",
      "Half a cent: a floating-point discount can round either way",
      f"SELECT D.OrderID, D.ProductID, P.ProductName, D.UnitPrice, D.Quantity, D.Discount, {LINE_FLOAT} AS ExtendedPrice "
      "FROM Products AS P JOIN {Order Details} AS D ON P.ProductID = D.ProductID",
      source='view "Order Details Extended"',
      wording={"sqlite": "SELECT D.OrderID, D.ProductID, P.ProductName, D.UnitPrice, D.Quantity, D.Discount, "
                         "ROUND(D.UnitPrice * D.Quantity * (1 - D.Discount) / 100, 4) * 100 AS ExtendedPrice "
                         "FROM Products AS P JOIN {Order Details} AS D ON P.ProductID = D.ProductID"},
      why={"sqlite": "SQLite's CAST AS DECIMAL does not round, so the rounding is written ROUND(x, 4)."},
      differs={**{e: (f"{n} of 2155 row(s) differ, first: {first}", f"{_HALF} {name} rounds some of them the other way.")
                  for e, name, n, first in (("sqlite", "SQLite", 26, "163.62, the key has 163.63"),
                                            ("postgres", "PostgreSQL", 28, "163.62, the key has 163.63"))},
               # DQ-0235 (2026-12-22): 19 rows before CAST rounded the digits.
               "x64base": ("23 of 2155 row(s) differ, first: 1133.83, the key has 1133.82",
                           "The discount is floating point. x64base reads the price at 15 digits before it rounds, so "
                           "half a cent always goes up, as it does on paper; SQL Server rounds these rows down. Every "
                           "difference is one cent.")}),
    money("N09", "The total of each order", "GROUP BY and SUM", _SUBTOTALS, source='view "Order Subtotals"'),
    money("N10", "1997 sales by product", "GROUP BY after a four-table join",
          f"SELECT C.CategoryName, P.ProductName, SUM({LINE}) AS ProductSales "
          "FROM Categories AS C JOIN Products AS P ON C.CategoryID = P.CategoryID "
          "JOIN {Order Details} AS D ON P.ProductID = D.ProductID JOIN Orders AS O ON O.OrderID = D.OrderID "
          "WHERE O.ShippedDate >= '1997-01-01' AND O.ShippedDate < '1998-01-01' "
          "GROUP BY C.CategoryName, P.ProductName", source='view "Product Sales for 1997"'),
    money("N11", "1997 sales by category", "A query that reads another query",
          "SELECT X.CategoryName, SUM(X.ProductSales) AS CategorySales FROM ("
          f"SELECT C.CategoryName, P.ProductName, SUM({LINE}) AS ProductSales "
          "FROM Categories AS C JOIN Products AS P ON C.CategoryID = P.CategoryID "
          "JOIN {Order Details} AS D ON P.ProductID = D.ProductID JOIN Orders AS O ON O.OrderID = D.OrderID "
          "WHERE O.ShippedDate >= '1997-01-01' AND O.ShippedDate < '1998-01-01' "
          "GROUP BY C.CategoryName, P.ProductName) AS X GROUP BY X.CategoryName",
          source='view "Category Sales for 1997"'),
    money("N12", "1997 orders by category and product",
          "The same sales counted by order date, not shipping date: compare it with N10",
          f"SELECT C.CategoryID, C.CategoryName, P.ProductName, SUM({LINE}) AS ProductSales "
          "FROM Categories AS C JOIN Products AS P ON C.CategoryID = P.CategoryID "
          "JOIN {Order Details} AS D ON P.ProductID = D.ProductID JOIN Orders AS O ON O.OrderID = D.OrderID "
          "WHERE O.OrderDate >= '1997-01-01' AND O.OrderDate < '1998-01-01' "
          "GROUP BY C.CategoryID, C.CategoryName, P.ProductName",
          source='view "Sales by Category" and procedure SalesByCategory'),
    money("N13", "1997 orders worth more than 2,500",
          "Joining tables to a query, then filtering on its total",
          f"SELECT S.Subtotal AS SaleAmount, O.OrderID, C.CompanyName, O.ShippedDate FROM ({_SUBTOTALS}) AS S "
          "JOIN Orders AS O ON O.OrderID = S.OrderID JOIN Customers AS C ON C.CustomerID = O.CustomerID "
          "WHERE S.Subtotal > 2500 AND O.ShippedDate >= '1997-01-01' AND O.ShippedDate < '1998-01-01'",
          source='view "Sales Totals by Amount"'),
    money("N14", "Every shipped order with its total", "IS NOT NULL leaves out the 21 orders not shipped yet",
          f"SELECT O.ShippedDate, O.OrderID, S.Subtotal FROM Orders AS O JOIN ({_SUBTOTALS}) AS S "
          "ON O.OrderID = S.OrderID WHERE O.ShippedDate IS NOT NULL",
          source='views "Summary of Sales by Quarter" and "Summary of Sales by Year"'),
    Q("N15", "The ten most expensive products", "Sorting, then keeping the first rows", _TOP10,
      source='procedure "Ten Most Expensive Products"', ordered=True,
      wording={"sqlserver": _TOP10.replace("SELECT ", "SELECT TOP (10) ", 1).replace(" LIMIT 10", "")},
      why={"sqlserver": WHY_TOP}),
    Q("N16", "Customers who never ordered", "LEFT JOIN keeps a customer with no order, as NULL",
      "SELECT C.CustomerID, C.CompanyName FROM Customers AS C LEFT JOIN Orders AS O "
      "ON C.CustomerID = O.CustomerID WHERE O.OrderID IS NULL"),
    Q("N17", "Each employee and their manager", "A table joined to itself; the top manager has none",
      "SELECT E.LastName, M.LastName AS Manager FROM Employees AS E LEFT JOIN Employees AS M "
      "ON E.ReportsTo = M.EmployeeID"),
    Q("N18", "How many orders have a region and a shipping date?", "COUNT(*) counts rows; COUNT(column) skips NULL",
      "SELECT COUNT(*) AS AllOrders, COUNT(ShipRegion) AS WithRegion, COUNT(ShippedDate) AS Shipped, "
      "COUNT(DISTINCT ShipCountry) AS Countries FROM Orders"),
    Q("N19", "Orders shipped late, by employee", "Comparing two dates in one row; HAVING filters groups",
      "SELECT EmployeeID, COUNT(*) AS Late FROM Orders WHERE ShippedDate > RequiredDate "
      "GROUP BY EmployeeID HAVING COUNT(*) >= 5"),
    Q("N20", "Average, lowest and highest freight", "How many decimals does an average of money keep?",
      "SELECT AVG(Freight) AS Average, MIN(Freight) AS Lowest, MAX(Freight) AS Highest FROM Orders"),
    Q("N21", "Is 'london' the same as 'London'?", "Upper and lower case in a comparison",
      "SELECT COUNT(*) AS Customers FROM Customers WHERE City = 'london'",
      differs={e: (_ONE + "0, the key has 6", f"{n} treats upper and lower case as different letters.")
               for e, n in (("sqlite", "SQLite"), ("duckdb", "DuckDB"), ("postgres", "PostgreSQL"))}),
    Q("N22", "Is 'ALFKI ' (with a space) the same as 'ALFKI'?", "Trailing spaces in a comparison",
      "SELECT COUNT(*) AS Customers FROM Customers WHERE CustomerID = 'ALFKI '",
      differs={e: (_ONE + "0, the key has 1", f"{n} counts the trailing space as a character.")
               for e, n in (("sqlite", "SQLite"), ("duckdb", "DuckDB"))}),
    Q("N23", "Average pieces per order line, by division", "What does dividing two whole numbers give?",
      "SELECT SUM(Quantity) / COUNT(*) AS Average FROM {Order Details}",
      differs={"duckdb": (_ONE + "23.813, the key has 23",
                          "DuckDB's / always gives a decimal answer; it writes whole-number division as //."),
               "x64base": (_ONE + "23.813, the key has 23",
                           "x64base expressions have no whole-number type, so / keeps the decimals.")}),
    Q("N24", "Orders placed in 1997, using BETWEEN", "The last day of a BETWEEN range",
      "SELECT COUNT(*) AS Orders FROM Orders WHERE OrderDate BETWEEN '1997-01-01' AND '1997-12-31'",
      differs={"sqlite": (_ONE + "406, the key has 408",
                          "SQLite has no date type. The text '1997-12-31 00:00:00' sorts after '1997-12-31', "
                          "so the two orders of the last day are lost.")}),
    Q("N25", "Which comes first, a missing region or a region?", "Where NULL sorts", _NULLS, ordered=True,
      wording={"sqlserver": _NULLS.replace("SELECT ", "SELECT TOP (5) ", 1).replace(" LIMIT 5", "")},
      why={"sqlserver": WHY_TOP},
      differs={e: ("5 of 5 row(s) differ, first: AK, the key has NULL",
                   f"{n} sorts NULL last; the SQL standard leaves the choice to each engine.")
               for e, n in (("duckdb", "DuckDB"), ("postgres", "PostgreSQL"))}),
    Q("N26", "Customers in A to Z order", "Sorting names with accents and apostrophes",
      "SELECT CompanyName FROM Customers ORDER BY CompanyName", ordered=True,
      differs={**{e: ("29 of 91 row(s) differ, " + _BERG,
                      f"{n} sorts by the bytes of the text: an apostrophe comes before every letter, and an "
                      "accented letter after z. SQL Server sorts by language rules.")
                  for e, n in (("sqlite", "SQLite"), ("duckdb", "DuckDB"), ("x64base", "x64base"))},
               "postgres": ("7 of 91 row(s) differ, " + _BERG,
                            "PostgreSQL also sorts by language rules here, but it counts the apostrophe in B's "
                            "Beverages, and SQL Server skips it. Only that one name moves.")}),
    Q("N27", "Every order line, rounded with exact decimals",
      "Half a cent again: exact decimals always round it up, floating point does not", _EXACT,
      wording={"sqlite": _EXACT.replace(LINE, "ROUND(D.UnitPrice * D.Quantity * (1 - D.Discount), 2)")},
      why={"sqlite": "SQLite's CAST AS DECIMAL does not round, so the rounding is written ROUND(x, 2)."},
      differs={"sqlite": ("14 of 2155 row(s) differ, first: 413.52, the key has 413.53",
                          "SQLite computes in floating point, where half a cent can be a hair less than half.")}),
]


def text_for(q: Q, engine: str) -> str:
    sql = q.wording.get(engine, q.sql)
    return sql.replace("{Order Details}", "OrderDetails" if engine == "x64base" else '"Order Details"')
