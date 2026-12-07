#include "test_case_fixture.h"

namespace
{

struct sqlite_fixture : public test_case_fixture
{
    sqlite_fixture()
        : test_case_fixture()
    {
        // According to the sqliteodbc documentation,
        // driver name is different on Windows and Unix.
        nanodbc::string const driver_name =
#ifdef _WIN32
            (NANODBC_TEXT("SQLite3 ODBC Driver"));
#else
            (NANODBC_TEXT("SQLite3"));
#endif

        connection_string_ =
            NANODBC_TEXT("Driver=") + driver_name + NANODBC_TEXT(";Database=nanodbc.db;");

        sqlite_cleanup(); // in case prior test exited without proper cleanup
    }

    virtual ~sqlite_fixture() noexcept { sqlite_cleanup(); }

    void sqlite_cleanup() noexcept
    {
        int success = std::remove("nanodbc.db");
        (void)success;
    }

    void before_catalog_test()
    {
        // Since SQLite does not have metadata tables,
        // we need to ensure, there is at least one table to search for.
        auto conn = connect();
        create_table(
            conn, NANODBC_TEXT("catalog_tables_test"), NANODBC_TEXT("(a int PRIMARY KEY, b text)"));
    }
};
} // namespace

TEST_CASE_METHOD(sqlite_fixture, "test_affected_rows", "[sqlite][affected_rows]")
{
    nanodbc::connection conn = connect();

    // CREATE TABLE  (CREATE DATABASE not supported)
    {
        auto result = execute(conn, NANODBC_TEXT("CREATE TABLE nanodbc_test_temp_table (i int)"));
        REQUIRE(result.has_affected_rows());
        REQUIRE(result.affected_rows() == 0);
    }
    // INSERT
    {
        nanodbc::result result;
        result = execute(conn, NANODBC_TEXT("INSERT INTO nanodbc_test_temp_table VALUES (1)"));
        REQUIRE(result.has_affected_rows());
        REQUIRE(result.affected_rows() == 1);
        result = execute(conn, NANODBC_TEXT("INSERT INTO nanodbc_test_temp_table VALUES (2)"));
        REQUIRE(result.affected_rows() == 1);
    }
    // SELECT
    {
        // auto result = execute(conn, NANODBC_TEXT("SELECT i FROM nanodbc_test_temp_table"));
        // REQUIRE(result.affected_rows() == 0);
    } // DELETE
    {
        auto result = execute(conn, NANODBC_TEXT("DELETE FROM nanodbc_test_temp_table"));
        REQUIRE(result.affected_rows() == 2);
        // then DROP TABLE
        {
            auto result2 = execute(conn, NANODBC_TEXT("DROP TABLE nanodbc_test_temp_table"));

            // NOTE: Older SQLite ODBC seem to return value cached from previous executions.
            //       Since SQLite ODBC 0.9996, this buggy behaviour has been fixed and
            //       now SQLRowCount always returns 0 for any DLL statement.
            REQUIRE_THAT(result2.affected_rows(), nanodbc::test::IsAnyOf({0, 2}));
        }
    }

    // DROP TABLE, without prior DELETE
    {
        execute(conn, NANODBC_TEXT("CREATE TABLE nanodbc_test_temp_table (i int)"));
        execute(conn, NANODBC_TEXT("INSERT INTO nanodbc_test_temp_table VALUES (1)"));
        execute(conn, NANODBC_TEXT("INSERT INTO nanodbc_test_temp_table VALUES (2)"));

        auto result = execute(conn, NANODBC_TEXT("DROP TABLE nanodbc_test_temp_table"));
        // NOTE: Older SQLite ODBC seem to return value cached from previous executions.
        //       Since SQLite ODBC 0.9996, this buggy behaviour has been fixed and
        //       now SQLRowCount always returns 0 for any DLL statement.
        REQUIRE_THAT(result.affected_rows(), nanodbc::test::IsAnyOf({0, 1}));
    }
}

TEST_CASE_METHOD(sqlite_fixture, "test_driver", "[sqlite][driver]")
{
    test_driver();
}

TEST_CASE_METHOD(sqlite_fixture, "test_driver_info", "[sqlite][driver][metadata][info]")
{
    test_driver_info();
}

TEST_CASE_METHOD(sqlite_fixture, "test_datasources", "[sqlite][datasources]")
{
    test_datasources();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_insert_integral", "[sqlite][batch][integral]")
{
    test_batch_insert_integral();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_rowset_size_apart_from_parameter_sets",
    "[sqlite][result][rowset]")
{
    test_rowset_size_apart_from_parameter_sets();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_delete", "[sqlite][batch][delete]")
{
    test_batch_delete();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_optional", "[sqlite][bind][null][optional]")
{
    test_bind_optional();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_bind_optional", "[sqlite][batch][null][optional]")
{
    test_batch_bind_optional();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_insert_null", "[sqlite][batch][null]")
{
    test_batch_insert_null();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_insert_mixed", "[sqlite][batch]")
{
    test_batch_insert_mixed();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_rows", "[sqlite][batch][bind_rows]")
{
    test_bind_rows();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_rows_null", "[sqlite][batch][bind_rows]")
{
    test_bind_rows_null();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_insert_string", "[sqlite][batch][string]")
{
    test_batch_insert_string();
}

TEST_CASE_METHOD(sqlite_fixture, "test_std_optional", "[sqlite][optional]")
{
    test_std_optional();
}

TEST_CASE_METHOD(sqlite_fixture, "test_std_any", "[sqlite][any]")
{
    test_std_any();
}

TEST_CASE_METHOD(sqlite_fixture, "test_std_variant", "[sqlite][variant]")
{
    test_std_variant();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_bind_timestamp_as_string",
    "[sqlite][statement][bind][timestamp]")
{
    test_bind_timestamp_as_string();
}

TEST_CASE_METHOD(sqlite_fixture, "test_blob", "[sqlite][blob]")
{
    test_blob();
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_list_catalogs", "[sqlite][catalog][catalogs]")
{
    before_catalog_test();

    auto conn = connect();
    REQUIRE(conn.connected());
    nanodbc::catalog catalog(conn);

    auto names = catalog.list_catalogs();
    // NOTE: SQLite ODBC behaviour tested below has been revealed with run-time experiments,
    //       and no documentation to confirm it has been found.
    REQUIRE(names.size() == 1);
    REQUIRE(names.front().empty());
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_list_schemas", "[sqlite][catalog][schemas]")
{
    before_catalog_test();

    auto conn = connect();
    REQUIRE(conn.connected());
    nanodbc::catalog catalog(conn);

    auto names = catalog.list_catalogs();
    // NOTE: SQLite ODBC behaviour tested below has been revealed with run-time experiments,
    //       and no documentation to confirm it has been found.
    REQUIRE(names.size() == 1);
    REQUIRE(names.front().empty());
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_list_table_types", "[sqlite][catalog][table_types]")
{
    before_catalog_test();
    test_catalog_list_table_types();
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_columns", "[sqlite][catalog][columns]")
{
    before_catalog_test();
    test_catalog_columns();
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_primary_keys", "[sqlite][catalog][primary_keys]")
{
    before_catalog_test();
    test_catalog_primary_keys();
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_tables", "[sqlite][catalog][tables]")
{
    before_catalog_test();
    test_catalog_tables();
}

TEST_CASE_METHOD(sqlite_fixture, "test_catalog_table_privileges", "[sqlite][catalog][tables]")
{
    before_catalog_test();
    test_catalog_table_privileges();
}

TEST_CASE_METHOD(sqlite_fixture, "test_column_descriptor", "[sqlite][columns]")
{
    test_column_descriptor();
}

TEST_CASE_METHOD(sqlite_fixture, "test_connection_environment", "[sqlite][connection]")
{
    test_connection_environment();
}

TEST_CASE_METHOD(sqlite_fixture, "test_connection_attributes", "[sqlite][connection][attributes]")
{
    test_connection_attributes();
}

TEST_CASE_METHOD(sqlite_fixture, "test_connection_per_thread", "[sqlite][connection][threads]")
{
    test_connection_per_thread();
}

TEST_CASE_METHOD(sqlite_fixture, "test_browse_connect_unsupported", "[sqlite][connection][browse]")
{
    test_browse_connect_unsupported();
}

TEST_CASE_METHOD(sqlite_fixture, "test_date", "[sqlite][date]")
{
    test_date();
}

TEST_CASE_METHOD(sqlite_fixture, "test_dbms_info", "[sqlite][dmbs][metadata][info]")
{
    test_dbms_info();

    // Additional SQLite-specific checks
    nanodbc::connection connection = connect();
    REQUIRE(connection.dbms_name() == NANODBC_TEXT("SQLite"));
}

TEST_CASE_METHOD(sqlite_fixture, "test_get_info", "[sqlite][dmbs][metadata][info]")
{
    test_get_info();
}

TEST_CASE_METHOD(sqlite_fixture, "test_decimal_conversion", "[sqlite][decimal][conversion]")
{
    // SQLite ODBC driver requires dedicated test.
    // The driver converts SQL DECIMAL value to C float value
    // without preserving DECIMAL(N,M) dimensions
    // and strips any trailing zeros.
    nanodbc::connection connection = connect();
    nanodbc::result results;

    create_table(
        connection, NANODBC_TEXT("test_decimal_conversion"), NANODBC_TEXT("(d decimal(9, 3))"));
    execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (12345.987);"));
    execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (5.6);"));
    execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (1);"));
    execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (-1.333);"));
    results =
        execute(connection, NANODBC_TEXT("select * from test_decimal_conversion order by 1 desc;"));

    REQUIRE(results.next());
    REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("12345.987"));

    REQUIRE(results.next());
    REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("5.6"));

    REQUIRE(results.next());
    REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("1"));

    REQUIRE(results.next());
    REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("-1.333"));
}

TEST_CASE_METHOD(sqlite_fixture, "test_error", "[sqlite][error]")
{
    test_error();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_error_message_carries_each_diagnostic_once",
    "[sqlite][error]")
{
    test_error_message_carries_each_diagnostic_once();
}

TEST_CASE_METHOD(sqlite_fixture, "test_exception", "[sqlite][exception]")
{
    test_exception();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_execute_multiple_transaction",
    "[sqlite][execute][transaction]")
{
    test_execute_multiple_transaction();
}

TEST_CASE_METHOD(sqlite_fixture, "test_execute_multiple", "[sqlite][execute]")
{
    test_execute_multiple();
}

// SQLite ODBC driver does not support SQL_ATTR_IMP_ROW_DESC
// and SQLGetStmtAttr invocation returns dummy handle,
// see
// https://github.com/softace/sqliteodbc/blob/9049782382ae15f753e8321de34c1568eafadbf7/sqlite3odbc.c#L9195
#if 0
TEST_CASE_METHOD(sqlite_fixture, "test_implementation_row_descriptor", "[sqlite][descriptor][ird]")
{
    test_implementation_row_descriptor();
}

TEST_CASE_METHOD(sqlite_fixture, "test_implementation_row_descriptor_with_expressions", "[sqlite][descriptor][ird]")
{
    test_implementation_row_descriptor_with_expressions();
}
#endif

TEST_CASE_METHOD(sqlite_fixture, "test_integral", "[sqlite][integral]")
{
    test_integral<sqlite_fixture>();
}

TEST_CASE_METHOD(sqlite_fixture, "test_integral_small_types", "[sqlite][integral]")
{
    test_integral_small_types();
}

TEST_CASE_METHOD(sqlite_fixture, "test_integral_small_types_batch", "[sqlite][integral][batch]")
{
    test_integral_small_types_batch();
}

TEST_CASE_METHOD(sqlite_fixture, "test_integral_boundary", "[sqlite][integral]")
{
    nanodbc::connection connection = connect();
    drop_table(connection, NANODBC_TEXT("test_integral_boundary"));

    // SQLite3 uses single storage class INTEGER for all integral SQL types
    execute(
        connection,
        NANODBC_TEXT(
            "create table test_integral_boundary(i1 tinyint,i2 smallint,i4 integer,i8 bigint);"));

    auto const sql =
        NANODBC_TEXT("insert into test_integral_boundary(i1,i2,i4,i8) values (?,?,?,?);");

    constexpr std::int16_t i1min = std::numeric_limits<std::int8_t>::min();
    constexpr auto i2min = std::numeric_limits<std::int16_t>::min();
    constexpr auto i4min = std::numeric_limits<std::int32_t>::min();
    constexpr auto i8min = std::numeric_limits<std::int64_t>::min();
    constexpr std::int16_t i1max = std::numeric_limits<std::int8_t>::max();
    constexpr auto i2max = std::numeric_limits<std::int16_t>::max();
    constexpr auto i4max = std::numeric_limits<std::int32_t>::max();
    constexpr auto i8max = std::numeric_limits<std::int64_t>::max();

    // min
    {
        nanodbc::statement statement(connection);
        prepare(statement, sql);
        statement.bind(0, &i1min);
        statement.bind(1, &i2min);
        statement.bind(2, &i4min);
        statement.bind(3, &i8min);
        REQUIRE(statement.connected());
        execute(statement);
    }

    // max
    {
        nanodbc::statement statement(connection);
        prepare(statement, sql);
        statement.bind(0, &i1max);
        statement.bind(1, &i2max);
        statement.bind(2, &i4max);
        statement.bind(3, &i8max);
        REQUIRE(statement.connected());
        execute(statement);
    }

    // query
    nanodbc::result result = execute(
        connection,
        NANODBC_TEXT("select i1,i2,i4,i8 from test_integral_boundary order by i1 asc;"));
    // min
    REQUIRE(result.next());
    // All of string converted values are incorrect
    // auto si1min = result.get<nanodbc::string>(0);
    // auto si2min = result.get<nanodbc::string>(1);
    // auto si4min = result.get<nanodbc::string>(2);
    // auto si8min = result.get<nanodbc::string>(3);
    REQUIRE(result.get<std::int16_t>(0) == static_cast<std::int16_t>(i1min));
    REQUIRE(result.get<std::int16_t>(1) == i2min);
    REQUIRE(result.get<std::int32_t>(2) == i4min);
    REQUIRE(result.get<std::int64_t>(3) == i8min);
    // max
    REQUIRE(result.next());
    REQUIRE(result.get<std::int16_t>(0) == static_cast<std::int16_t>(i1max));
    REQUIRE(result.get<std::int16_t>(1) == i2max);
    REQUIRE(result.get<std::int32_t>(2) == i4max);
    REQUIRE(result.get<std::int64_t>(3) == i8max);
    // query end
    REQUIRE(!result.next());
}

TEST_CASE_METHOD(sqlite_fixture, "test_integral_to_string_conversion", "[sqlite][integral]")
{
    test_integral_to_string_conversion();
}

TEST_CASE_METHOD(sqlite_fixture, "test_move", "[sqlite][move]")
{
    test_move();
}

TEST_CASE_METHOD(sqlite_fixture, "test_null", "[sqlite][null]")
{
    test_null();
}

TEST_CASE_METHOD(sqlite_fixture, "test_nullptr_nulls", "[sqlite][null]")
{
    test_nullptr_nulls();
}

TEST_CASE_METHOD(sqlite_fixture, "test_null_with_bound_columns_unbound", "[sqlite][null][unbound]")
{
    test_null_with_bound_columns_unbound();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_at_end", "[sqlite][result]")
{
    test_result_at_end();
}

TEST_CASE_METHOD(sqlite_fixture, "test_statement_open_close", "[sqlite][statement]")
{
    test_statement_open_close();
}

TEST_CASE_METHOD(sqlite_fixture, "test_affected_rows_counts", "[sqlite][statement][affected_rows]")
{
    test_affected_rows_counts();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_null_array", "[sqlite][null]")
{
    test_bind_null_array();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_null_sentry", "[sqlite][statement]")
{
    test_bind_null_sentry();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_binary_null_sentry", "[sqlite][binary][null]")
{
    test_bind_binary_null_sentry();
}

TEST_CASE_METHOD(sqlite_fixture, "test_timeouts", "[sqlite][statement]")
{
    test_timeouts();
}

TEST_CASE_METHOD(sqlite_fixture, "test_statement_parameter_description", "[sqlite][statement]")
{
    test_statement_parameter_description();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_rowset_navigation", "[sqlite][result][rowset]")
{
    test_result_rowset_navigation();
}

TEST_CASE_METHOD(sqlite_fixture, "test_scrollable_cursor", "[sqlite][result][cursor][scroll]")
{
    test_scrollable_cursor();
}

TEST_CASE_METHOD(sqlite_fixture, "test_execute_direct_batch_ops", "[sqlite][statement][batch]")
{
    test_execute_direct_batch_ops();
}

TEST_CASE_METHOD(sqlite_fixture, "test_string_aggregate", "[sqlite][result][string]")
{
    test_string_aggregate();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_execute_prepared_statement_repeatedly",
    "[sqlite][statement][prepare]")
{
    test_execute_prepared_statement_repeatedly();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_arithmetic_null_sentry", "[sqlite][bind][null]")
{
    test_bind_arithmetic_null_sentry();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_nested_transaction_rollback",
    "[sqlite][transaction][rollback]")
{
    test_nested_transaction_rollback();
}

TEST_CASE_METHOD(sqlite_fixture, "test_transaction_restores_autocommit", "[sqlite][transaction]")
{
    test_transaction_restores_autocommit();
}

TEST_CASE_METHOD(sqlite_fixture, "test_set_attribute", "[sqlite][connection][attributes]")
{
    test_set_attribute();
}

TEST_CASE_METHOD(sqlite_fixture, "test_long_text_chunk_boundaries", "[sqlite][result][string]")
{
    test_long_text_chunk_boundaries();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_unbind", "[sqlite][result][unbind]")
{
    test_result_unbind();
}

TEST_CASE_METHOD(sqlite_fixture, "test_is_null_binary", "[sqlite][binary][null]")
{
    test_is_null_binary();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_accessors", "[sqlite][result][accessors]")
{
    test_result_accessors();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_iterator", "[sqlite][result][iterator]")
{
    test_result_iterator();
}

TEST_CASE_METHOD(sqlite_fixture, "test_simple", "[sqlite]")
{
    test_simple();
}

TEST_CASE_METHOD(sqlite_fixture, "test_statement_usable_when_result_gone", "[sqlite][statement]")
{
    test_statement_usable_when_result_gone();
}

TEST_CASE_METHOD(sqlite_fixture, "test_string", "[sqlite][string]")
{
    test_string();
}

TEST_CASE_METHOD(sqlite_fixture, "test_string_vector", "[sqlite][string]")
{
    test_string_vector();
}

TEST_CASE_METHOD(sqlite_fixture, "test_string_view_vector", "[sqlite][string]")
{
    test_string_view_vector();
}

TEST_CASE_METHOD(sqlite_fixture, "test_batch_binary", "[sqlite][binary]")
{
    test_batch_binary();
}

#if defined(_MSC_VER)
TEST_CASE_METHOD(sqlite_fixture, "test_win32_variant", "[sqlite][variant][windows]")
{
    test_win32_variant();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_win32_variant_null_literal",
    "[sqlite][variant][windows][null]")
{
    test_win32_variant_null_literal();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_win32_variant_row_cached_result",
    "[sqlite][variant][windows]")
{
    test_win32_variant_row_cached_result();
}
#endif // _MSC_VER

TEST_CASE_METHOD(sqlite_fixture, "test_time", "[sqlite][time]")
{
    test_time();
}

TEST_CASE_METHOD(sqlite_fixture, "test_transaction", "[sqlite][transaction]")
{
    test_transaction();
}

TEST_CASE_METHOD(sqlite_fixture, "test_while_not_end_iteration", "[sqlite][looping]")
{
    test_while_not_end_iteration();
}

TEST_CASE_METHOD(sqlite_fixture, "test_while_next_iteration", "[sqlite][looping]")
{
    test_while_next_iteration();
}

TEST_CASE_METHOD(sqlite_fixture, "test_connection_catalog_name", "[sqlite][connection][metadata]")
{
    test_connection_catalog_name();
}

TEST_CASE_METHOD(sqlite_fixture, "test_get_info_widest", "[sqlite][metadata][info]")
{
    test_get_info_widest();
}

TEST_CASE_METHOD(sqlite_fixture, "test_statement_cancel", "[sqlite][statement]")
{
    test_statement_cancel();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_iterator_post_increment", "[sqlite][looping]")
{
    test_result_iterator_post_increment();
}

TEST_CASE_METHOD(sqlite_fixture, "test_result_column_metadata", "[sqlite][result][metadata]")
{
    test_result_column_metadata();
}

TEST_CASE_METHOD(sqlite_fixture, "test_handle_copy_move_and_swap", "[sqlite][handle]")
{
    test_handle_copy_move_and_swap();
}

TEST_CASE_METHOD(sqlite_fixture, "test_just_execute_forms", "[sqlite][execute]")
{
    test_just_execute_forms();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_every_form", "[sqlite][bind][batch]")
{
    test_bind_every_form();
}

TEST_CASE_METHOD(sqlite_fixture, "test_connect_by_datasource_name", "[sqlite][connection][dsn]")
{
    test_connect_by_datasource_name();
}

TEST_CASE_METHOD(sqlite_fixture, "test_get_every_ctype", "[sqlite][result][types]")
{
    test_get_every_ctype();
}

TEST_CASE_METHOD(sqlite_fixture, "test_statement_timeout", "[sqlite][statement]")
{
    test_statement_timeout();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_wide_strings_with_sentry", "[sqlite][bind][unicode]")
{
    test_bind_wide_strings_with_sentry();
}

TEST_CASE_METHOD(
    sqlite_fixture,
    "test_parameter_metadata_before_description",
    "[sqlite][statement]")
{
    test_parameter_metadata_before_description();
}

TEST_CASE_METHOD(sqlite_fixture, "test_binary_read_shapes", "[sqlite][result][binary]")
{
    test_binary_read_shapes();
}

TEST_CASE_METHOD(sqlite_fixture, "test_get_chunks", "[sqlite][result][chunks]")
{
    test_get_chunks();
}

TEST_CASE_METHOD(sqlite_fixture, "test_null_long_text_fallback", "[sqlite][result][null]")
{
    test_null_long_text_fallback();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_date_to_timestamp_parameter", "[sqlite][bind][date]")
{
    test_bind_date_to_timestamp_parameter();
}

TEST_CASE_METHOD(sqlite_fixture, "test_bind_null_in_single_row_batch", "[sqlite][bind][null]")
{
    test_bind_null_in_single_row_batch();
}
