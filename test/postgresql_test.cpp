#include "test_case_fixture.h"

#include <cstdio>
#include <cstdlib>

namespace
{
struct postgresql_fixture : public test_case_fixture
{
    postgresql_fixture()
        : test_case_fixture()
    {
        // connection string from command line or NANODBC_TEST_CONNSTR environment variable
        if (connection_string_.empty())
            connection_string_ = get_env("NANODBC_TEST_CONNSTR_PGSQL");
    }

    // Whether the driver can report the implementation row descriptor of a prepared but
    // not yet executed statement, which is how the IRD tests below use it.
    //
    // Only some psqlODBC versions can. The rest fail to read even SQL_DESC_COUNT, and
    // without leaving a diagnostic record to explain why, so this is probed the same way
    // the tests use the IRD rather than compiling them out for every version.
    bool supports_implementation_row_descriptor()
    {
        try
        {
            auto c = connect();
            nanodbc::statement s(c, NANODBC_TEXT("select 1;"));
            nanodbc::implementation_row_descriptor ird(s);
            return ird.count() > 0;
        }
        catch (nanodbc::database_error const&)
        {
            return false;
        }
    }
};
} // namespace

TEST_CASE_METHOD(postgresql_fixture, "test_driver", "[postgresql][driver]")
{
    test_driver();
}

TEST_CASE_METHOD(postgresql_fixture, "test_driver_info", "[postgresql][driver][metadata][info]")
{
    test_driver_info();
}

TEST_CASE_METHOD(postgresql_fixture, "test_datasources", "[postgresql][datasources]")
{
    test_datasources();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_bind_timestamp_as_string",
    "[postgresql][statement][bind][timestamp]")
{
    test_bind_timestamp_as_string();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_insert_integer", "[postgresql][batch][integral]")
{
    test_batch_insert_integral();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_rowset_size_apart_from_parameter_sets",
    "[postgresql][result][rowset]")
{
    test_rowset_size_apart_from_parameter_sets();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_delete", "[postgresql][batch][delete]")
{
    test_batch_delete();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_optional", "[postgresql][bind][null][optional]")
{
    test_bind_optional();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_batch_bind_optional",
    "[postgresql][batch][null][optional]")
{
    test_batch_bind_optional();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_insert_null", "[postgresql][batch][null]")
{
    test_batch_insert_null();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_insert_string", "[postgresql][batch][string]")
{
    test_batch_insert_string();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_insert_mixed", "[postgresql][batch]")
{
    test_batch_insert_mixed();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_rows", "[postgresql][batch][bind_rows]")
{
    test_bind_rows();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_rows_null", "[postgresql][batch][bind_rows]")
{
    test_bind_rows_null();
}

TEST_CASE_METHOD(postgresql_fixture, "test_std_optional", "[postgresql][optional]")
{
    test_std_optional();
}

TEST_CASE_METHOD(postgresql_fixture, "test_std_any", "[postgresql][any]")
{
    test_std_any();
}

TEST_CASE_METHOD(postgresql_fixture, "test_std_any_column_types", "[postgresql][any]")
{
    test_std_any_column_types();
}

TEST_CASE_METHOD(postgresql_fixture, "test_std_variant", "[postgresql][variant]")
{
    test_std_variant();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_catalog_list_catalogs",
    "[postgresql][catalog][catalogs]")
{
    test_catalog_list_catalogs();
}

TEST_CASE_METHOD(postgresql_fixture, "test_catalog_list_schemas", "[postgresql][catalog][schemas]")
{
    test_catalog_list_schemas();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_catalog_list_table_types",
    "[postgresql][catalog][table_types]")
{
    test_catalog_list_table_types();
}

TEST_CASE_METHOD(postgresql_fixture, "test_catalog_columns", "[postgresql][catalog][columns]")
{
    test_catalog_columns();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_catalog_primary_keys",
    "[postgresql][catalog][primary_keys]")
{
    test_catalog_primary_keys();
}

TEST_CASE_METHOD(postgresql_fixture, "test_catalog_tables", "[postgresql][catalog][tables]")
{
    test_catalog_tables();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_catalog_table_privileges",
    "[postgresql][catalog][tables]")
{
    test_catalog_table_privileges();
}

TEST_CASE_METHOD(postgresql_fixture, "test_column_descriptor", "[postgresql][columns]")
{
    test_column_descriptor();
}

TEST_CASE_METHOD(postgresql_fixture, "test_connection_environment", "[postgresql][connection]")
{
    test_connection_environment();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_connection_attributes",
    "[postgresql][connection][attributes]")
{
    test_connection_attributes();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_connection_per_thread",
    "[postgresql][connection][threads]")
{
    test_connection_per_thread();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_browse_connect_unsupported",
    "[postgresql][connection][browse]")
{
    test_browse_connect_unsupported();
}

TEST_CASE_METHOD(postgresql_fixture, "test_dbms_info", "[postgresql][dmbs][metadata][info]")
{
    test_dbms_info();
}

TEST_CASE_METHOD(postgresql_fixture, "test_get_info", "[postgresql][dmbs][metadata][info]")
{
    test_get_info();
}

TEST_CASE_METHOD(postgresql_fixture, "test_decimal_conversion", "[postgresql][decimal][conversion]")
{
    test_decimal_conversion();
}

TEST_CASE_METHOD(postgresql_fixture, "test_error", "[postgresql][error]")
{
    test_error();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_error_message_carries_each_diagnostic_once",
    "[postgresql][error]")
{
    test_error_message_carries_each_diagnostic_once();
}

TEST_CASE_METHOD(postgresql_fixture, "test_exception", "[postgresql][exception]")
{
    test_exception();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_execute_multiple_transaction",
    "[postgresql][execute][transaction]")
{
    test_execute_multiple_transaction();
}

TEST_CASE_METHOD(postgresql_fixture, "test_execute_multiple", "[postgresql][execute]")
{
    test_execute_multiple();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_implementation_row_descriptor",
    "[postgresql][descriptor][ird]")
{
    if (!supports_implementation_row_descriptor())
    {
        WARN("skipped: driver does not implement the implementation row descriptor");
        return;
    }

    test_implementation_row_descriptor();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_implementation_row_descriptor_with_expressions",
    "[postgresql][descriptor][ird]")
{
    if (!supports_implementation_row_descriptor())
    {
        WARN("skipped: driver does not implement the implementation row descriptor");
        return;
    }

    test_implementation_row_descriptor_with_expressions();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_implementation_row_descriptor_auto_unique_value",
    "[postgresql][descriptor][ird]")
{
    if (!supports_implementation_row_descriptor())
    {
        WARN("skipped: driver does not implement the implementation row descriptor");
        return;
    }

    auto c = connect();

    create_table(
        c, NANODBC_TEXT("test_implementation_row_descriptor_auto_unique_value"), NANODBC_TEXT(R"(
fid serial PRIMARY KEY,
name varchar(60)
)"));

    auto const sql =
        NANODBC_TEXT("SELECT fid, name FROM test_implementation_row_descriptor_auto_unique_value");
    nanodbc::statement s(c, sql);
    nanodbc::implementation_row_descriptor ird(s);
    REQUIRE(ird.count() == 2);
    REQUIRE(ird.auto_unique_value(0));
    REQUIRE(!ird.auto_unique_value(1));
}

TEST_CASE_METHOD(postgresql_fixture, "test_integral", "[postgresql][integral]")
{
    test_integral<postgresql_fixture>();
}

TEST_CASE_METHOD(postgresql_fixture, "test_integral_small_types", "[postgresql][integral]")
{
    test_integral_small_types();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_integral_small_types_batch",
    "[postgresql][integral][batch]")
{
    test_integral_small_types_batch();
}

TEST_CASE_METHOD(postgresql_fixture, "test_integral_to_string_conversion", "[postgresql][integral]")
{
    test_integral_to_string_conversion();
}

TEST_CASE_METHOD(postgresql_fixture, "test_move", "[postgresql][move]")
{
    test_move();
}

TEST_CASE_METHOD(postgresql_fixture, "test_null", "[postgresql][null]")
{
    test_null();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_null_with_bound_columns_unbound",
    "[postgresql][null][unbound]")
{
    test_null_with_bound_columns_unbound();
}

TEST_CASE_METHOD(postgresql_fixture, "test_result_at_end", "[postgresql][result]")
{
    test_result_at_end();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_temporal_conversions",
    "[postgresql][date][time][timestamp]")
{
    test_temporal_conversions();
}

TEST_CASE_METHOD(postgresql_fixture, "test_statement_open_close", "[postgresql][statement]")
{
    test_statement_open_close();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_affected_rows_counts",
    "[postgresql][statement][affected_rows]")
{
    test_affected_rows_counts();
}

TEST_CASE_METHOD(postgresql_fixture, "test_boolean_column", "[postgresql][boolean]")
{
    test_boolean_column();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_null_array", "[postgresql][null]")
{
    test_bind_null_array();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_null_sentry", "[postgresql][statement]")
{
    test_bind_null_sentry();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_binary_null_sentry", "[postgresql][binary][null]")
{
    test_bind_binary_null_sentry();
}

TEST_CASE_METHOD(postgresql_fixture, "test_timeouts", "[postgresql][statement]")
{
    test_timeouts();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_statement_parameter_description",
    "[postgresql][statement]")
{
    test_statement_parameter_description();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_result_rowset_navigation",
    "[postgresql][result][rowset]")
{
    test_result_rowset_navigation();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_scrollable_cursor",
    "[postgresql][result][cursor][scroll]")
{
    test_scrollable_cursor();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_execute_direct_batch_ops",
    "[postgresql][statement][batch]")
{
    test_execute_direct_batch_ops();
}

TEST_CASE_METHOD(postgresql_fixture, "test_string_aggregate", "[postgresql][result][string]")
{
    test_string_aggregate();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_execute_prepared_statement_repeatedly",
    "[postgresql][statement][prepare]")
{
    test_execute_prepared_statement_repeatedly();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_arithmetic_null_sentry", "[postgresql][bind][null]")
{
    test_bind_arithmetic_null_sentry();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_nested_transaction_rollback",
    "[postgresql][transaction][rollback]")
{
    test_nested_transaction_rollback();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_transaction_restores_autocommit",
    "[postgresql][transaction]")
{
    test_transaction_restores_autocommit();
}

TEST_CASE_METHOD(postgresql_fixture, "test_set_attribute", "[postgresql][connection][attributes]")
{
    test_set_attribute();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_long_text_chunk_boundaries",
    "[postgresql][result][string]")
{
    test_long_text_chunk_boundaries();
}

TEST_CASE_METHOD(postgresql_fixture, "test_result_unbind", "[postgresql][result][unbind]")
{
    test_result_unbind();
}

TEST_CASE_METHOD(postgresql_fixture, "test_is_null_binary", "[postgresql][binary][null]")
{
    test_is_null_binary();
}

TEST_CASE_METHOD(postgresql_fixture, "test_result_accessors", "[postgresql][result][accessors]")
{
    test_result_accessors();
}

TEST_CASE_METHOD(postgresql_fixture, "test_result_iterator", "[postgresql][result][iterator]")
{
    test_result_iterator();
}

TEST_CASE_METHOD(postgresql_fixture, "test_simple", "[postgresql]")
{
    test_simple();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_statement_usable_when_result_gone",
    "[postgresql][statement]")
{
    test_statement_usable_when_result_gone();
}

TEST_CASE_METHOD(postgresql_fixture, "test_string", "[postgresql][string]")
{
    test_string();
}

TEST_CASE_METHOD(postgresql_fixture, "test_string_vector", "[postgresql][string]")
{
    test_string_vector();
}

TEST_CASE_METHOD(postgresql_fixture, "test_string_view_vector", "[postgresql][string]")
{
    test_string_view_vector();
}

TEST_CASE_METHOD(postgresql_fixture, "test_blob_binary", "[postgresql][blob][binary]")
{
    test_blob_binary();
}

TEST_CASE_METHOD(postgresql_fixture, "test_batch_binary", "[postgresql][binary]")
{
    test_batch_binary();
}

TEST_CASE_METHOD(postgresql_fixture, "test_time", "[postgresql][time]")
{
    test_time();
}

TEST_CASE_METHOD(postgresql_fixture, "test_time_without_time_zone", "[postgresql][time][timezone]")
{
    auto connection = connect();
    create_table(
        connection, NANODBC_TEXT("test_time_without_tz"), NANODBC_TEXT("t time without time zone"));

    // insert
    execute(
        connection,
        NANODBC_TEXT(
            "insert into test_time_without_tz(t) values "
            "('2006-12-30 13:45:12.345'::time with time zone);"));

    // select
    {
        auto result = execute(connection, NANODBC_TEXT("select t from test_time_without_tz;"));
        REQUIRE(result.next());
        auto t = result.get<nanodbc::time>(0);
        REQUIRE(t.hour > 0);
        REQUIRE(t.min == 45);
        REQUIRE(t.sec == 12);
    }
}

TEST_CASE_METHOD(postgresql_fixture, "test_time_with_time_zone", "[postgresql][time][timezone]")
{
    auto connection = connect();
    create_table(
        connection, NANODBC_TEXT("test_time_with_tz"), NANODBC_TEXT("t time with time zone"));

    // insert
    execute(
        connection,
        NANODBC_TEXT(
            "insert into test_time_with_tz(t) values "
            "('2006-12-30 13:45:12.345-08:00'::time with time zone);"));

    // select
    {
        auto result = execute(connection, NANODBC_TEXT("select t from test_time_with_tz;"));
        REQUIRE(result.next());
        // pgsqlODBC reports 'time with time zone' as SQL_WVARCHAR, not SQL_TIME.
        // See https://github.com/lexicalunit/nanodbc/pull/229
        // (Notice, lexicalunit/nanodbc has been archived now)
        auto t = result.get<nanodbc::string>(0);
        REQUIRE(t == NANODBC_TEXT("13:45:12.345-08"));
    }
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_timestamp_without_time_zone",
    "[postgresql][timestamp][timezone]")
{
    auto connection = connect();
    create_table(
        connection,
        NANODBC_TEXT("test_timestamp_without_tz"),
        NANODBC_TEXT("t timestamp without time zone"));

    // insert
    execute(
        connection,
        NANODBC_TEXT(
            "insert into test_timestamp_without_tz(t) values "
            "('2006-12-30 13:45:12.345'::timestamp with time zone);"));

    // select
    {
        auto result = execute(connection, NANODBC_TEXT("select t from test_timestamp_without_tz;"));
        REQUIRE(result.next());
        auto t = result.get<nanodbc::timestamp>(0);
        REQUIRE(t.year == 2006);
        REQUIRE(t.month == 12);
        REQUIRE(t.day == 30);
        REQUIRE(t.hour > 0);
        REQUIRE(t.min == 45);
        REQUIRE(t.sec == 12);
        REQUIRE(t.fract > 0);
    }
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_timestamp_with_time_zone",
    "[postgresql][timestamp][timezone]")
{
    auto connection = connect();
    create_table(
        connection,
        NANODBC_TEXT("test_timestamp_with_tz"),
        NANODBC_TEXT("t timestamp with time zone"));

    // insert
    execute(
        connection,
        NANODBC_TEXT(
            "insert into test_timestamp_with_tz(t) values "
            "('2006-12-30 13:45:12.345-08:00'::timestamp with time zone);"));

    // select
    {
        auto result = execute(connection, NANODBC_TEXT("select t from test_timestamp_with_tz;"));
        REQUIRE(result.next());
        // Note, unlike 'time with time zone' reported as SQL_WVARCHAR, but not SQL_TIME,
        // 'timestamp with time zone' seems reported as SQL_TIMESTAMP.
        auto t = result.get<nanodbc::timestamp>(0);
        REQUIRE(t.year == 2006);
        REQUIRE(t.month == 12);
        REQUIRE(t.day == 30);
        REQUIRE(t.hour > 0);
        REQUIRE(t.min == 45);
        REQUIRE(t.sec == 12);
        REQUIRE(t.fract > 0);
    }
}

TEST_CASE_METHOD(postgresql_fixture, "test_transaction", "[postgresql][transaction]")
{
    test_transaction();
}

#if defined(_MSC_VER)
TEST_CASE_METHOD(postgresql_fixture, "test_win32_variant", "[postgresql][variant][windows]")
{
    test_win32_variant();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_win32_variant_null_literal",
    "[postgresql][variant][windows][null]")
{
    test_win32_variant_null_literal();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_win32_variant_row_cached_result",
    "[postgresql][variant][windows]")
{
    test_win32_variant_row_cached_result();
}
#endif // _MSC_VER

TEST_CASE_METHOD(postgresql_fixture, "test_while_not_end_iteration", "[postgresql][looping]")
{
    test_while_not_end_iteration();
}

TEST_CASE_METHOD(postgresql_fixture, "test_while_next_iteration", "[postgresql][looping]")
{
    test_while_next_iteration();
}

TEST_CASE_METHOD(postgresql_fixture, "test_statement_prepare_reuse", "[postgresql][looping]")
{
    test_statement_prepare_reuse();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_connection_catalog_name",
    "[postgresql][connection][metadata]")
{
    test_connection_catalog_name();
}

TEST_CASE_METHOD(postgresql_fixture, "test_get_info_widest", "[postgresql][metadata][info]")
{
    test_get_info_widest();
}

TEST_CASE_METHOD(postgresql_fixture, "test_statement_cancel", "[postgresql][statement]")
{
    test_statement_cancel();
}

TEST_CASE_METHOD(postgresql_fixture, "test_result_iterator_post_increment", "[postgresql][looping]")
{
    test_result_iterator_post_increment();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_result_column_metadata",
    "[postgresql][result][metadata]")
{
    test_result_column_metadata();
}

TEST_CASE_METHOD(postgresql_fixture, "test_handle_copy_move_and_swap", "[postgresql][handle]")
{
    test_handle_copy_move_and_swap();
}

TEST_CASE_METHOD(postgresql_fixture, "test_just_execute_forms", "[postgresql][execute]")
{
    test_just_execute_forms();
}

TEST_CASE_METHOD(postgresql_fixture, "test_bind_every_form", "[postgresql][bind][batch]")
{
    test_bind_every_form();
}

TEST_CASE_METHOD(postgresql_fixture, "test_get_every_ctype", "[postgresql][result][types]")
{
    test_get_every_ctype();
}

TEST_CASE_METHOD(postgresql_fixture, "test_statement_timeout", "[postgresql][statement]")
{
    test_statement_timeout();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_parameter_metadata_before_description",
    "[postgresql][statement]")
{
    test_parameter_metadata_before_description();
}

TEST_CASE_METHOD(postgresql_fixture, "test_binary_read_shapes", "[postgresql][result][binary]")
{
    test_binary_read_shapes();
}

TEST_CASE_METHOD(postgresql_fixture, "test_get_chunks", "[postgresql][result][chunks]")
{
    test_get_chunks();
}

TEST_CASE_METHOD(postgresql_fixture, "test_null_long_text_fallback", "[postgresql][result][null]")
{
    test_null_long_text_fallback();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_bind_date_to_timestamp_parameter",
    "[postgresql][bind][date]")
{
    test_bind_date_to_timestamp_parameter();
}

TEST_CASE_METHOD(
    postgresql_fixture,
    "test_bind_null_in_single_row_batch",
    "[postgresql][bind][null]")
{
    test_bind_null_in_single_row_batch();
}
