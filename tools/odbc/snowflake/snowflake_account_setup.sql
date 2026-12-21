-- snowflake_account_setup.sql -- one-time setup of the trial account for x64base (DQ-0227, AIF-211).
-- Paste into a Snowsight SQL worksheet and run it ONE STATEMENT AT A TIME, top to bottom.
-- Written from Snowflake's documentation before an account existed: not yet run.
-- The runbook explains each step: docs/maintenance/lanes/snowflake/SNOWFLAKE_TRIAL_RUNBOOK_V1.md
--
-- What it makes: a small warehouse that stops itself, a 10-credit monthly cap on that warehouse,
-- a role that can only read the sample data, and a service user for dottalkpp that can sign in only
-- from your address. Your own login is not changed, so a new home address cannot lock you out.

USE ROLE ACCOUNTADMIN;

-- 1. Compute: the smallest size, off after 60 idle seconds, on again by itself.
CREATE WAREHOUSE IF NOT EXISTS X64BASE_WH
  WAREHOUSE_SIZE = 'XSMALL' AUTO_SUSPEND = 60 AUTO_RESUME = TRUE INITIALLY_SUSPENDED = TRUE;

-- 2. A spending stop: 10 credits a month, then the warehouse is suspended.
CREATE OR REPLACE RESOURCE MONITOR X64BASE_CAP
  WITH CREDIT_QUOTA = 10 FREQUENCY = MONTHLY START_TIMESTAMP = IMMEDIATELY
  TRIGGERS ON 80 PERCENT DO NOTIFY ON 100 PERCENT DO SUSPEND;
ALTER WAREHOUSE X64BASE_WH SET RESOURCE_MONITOR = X64BASE_CAP;

-- 3. The sample data. This should list TPCH_SF1.
SHOW SCHEMAS IN DATABASE SNOWFLAKE_SAMPLE_DATA;
-- Only if the line above says the database does not exist, run this one:
-- CREATE DATABASE SNOWFLAKE_SAMPLE_DATA FROM SHARE SFC_SAMPLES.SAMPLE_DATA;

-- 4. A role that can read the sample data and use that warehouse, nothing else.
CREATE ROLE IF NOT EXISTS X64BASE_READER;
GRANT IMPORTED PRIVILEGES ON DATABASE SNOWFLAKE_SAMPLE_DATA TO ROLE X64BASE_READER;
GRANT USAGE ON WAREHOUSE X64BASE_WH TO ROLE X64BASE_READER;

-- 5. Your address as Snowflake sees it. Copy the result.
SELECT CURRENT_IP_ADDRESS();

-- 6. A network policy for that one address. REPLACE 203.0.113.10 with the result of step 5.
CREATE DATABASE IF NOT EXISTS X64BASE_ADMIN;
CREATE OR REPLACE NETWORK RULE X64BASE_ADMIN.PUBLIC.X64BASE_HOME_IP
  MODE = INGRESS TYPE = IPV4 VALUE_LIST = ('203.0.113.10');
CREATE NETWORK POLICY IF NOT EXISTS X64BASE_HOME
  ALLOWED_NETWORK_RULE_LIST = ('X64BASE_ADMIN.PUBLIC.X64BASE_HOME_IP');

-- 7. The service user. It has no password; it signs in with a token only.
CREATE USER IF NOT EXISTS X64BASE_SVC
  TYPE = SERVICE DEFAULT_ROLE = X64BASE_READER DEFAULT_WAREHOUSE = X64BASE_WH
  COMMENT = 'dottalkpp ODBC client, read-only';
ALTER USER X64BASE_SVC SET NETWORK_POLICY = X64BASE_HOME;
GRANT ROLE X64BASE_READER TO USER X64BASE_SVC;

-- 8. The two names the DSN needs, joined by a hyphen: <organization>-<account>.
SELECT CURRENT_ORGANIZATION_NAME() || '-' || CURRENT_ACCOUNT_NAME();

-- 9. LAST, when dottalkpp is open at its password prompt (runbook step 5): the token.
--    It is shown once, in the token_secret column. Paste it only at that prompt: never in a chat,
--    a file or a script.
ALTER USER X64BASE_SVC ADD PROGRAMMATIC ACCESS TOKEN X64BASE_GRIMWOOD
  ROLE_RESTRICTION = 'X64BASE_READER' DAYS_TO_EXPIRY = 30;

-- LATER, if your home address changes (the connection is then refused with an address message):
-- ALTER NETWORK RULE X64BASE_ADMIN.PUBLIC.X64BASE_HOME_IP SET VALUE_LIST = ('new.address.here');

-- LATER, to cancel the token:
-- ALTER USER X64BASE_SVC REMOVE PROGRAMMATIC ACCESS TOKEN X64BASE_GRIMWOOD;
