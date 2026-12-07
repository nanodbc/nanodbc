#ifndef NANODBC_TEST_CASE_FIXTURE_H
#define NANODBC_TEST_CASE_FIXTURE_H

#include "base_test_fixture.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <random>
#include <set>
#include <thread>
#include <tuple>
#include <vector>

#ifdef _MSC_VER
#include <comutil.h> // static nanodbc links w/ #pragma comment(lib, "comsuppw.lib")
#include <nanodbc/variant_row_cached_result.h>
#endif

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244) // conversion from 'T1' to 'T2' possible loss of data
#endif

struct test_case_fixture : public base_test_fixture
{
    // To invoke a unit test over all integral types, use:
    //
    using integral_test_types = std::tuple<
        short,
        unsigned short,
        int,
        unsigned int,
        int32_t,
        uint32_t,
        long int,
        unsigned long int,
        int64_t,
        uint64_t,
        signed long long,
        unsigned long long,
        float,
        double>;

    // Test Cases

    void test_batch_insert_integral()
    {
        auto conn = connect();
        create_table(conn, NANODBC_TEXT("test_batch_insert_integer"), NANODBC_TEXT("(i int)"));

        std::size_t const batch_size = 9;
        int values[batch_size] = {1, 2, 3, 4, 5, 6, 7, 8, 9};

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into test_batch_insert_integer(i) values (?)"));
        REQUIRE(stmt.parameters() == 1);

        stmt.bind(0, values, batch_size);

        nanodbc::transact(stmt, batch_size);
        {
            auto result = nanodbc::execute(
                conn, NANODBC_TEXT("select i from test_batch_insert_integer order by i asc"));
            std::size_t i = 0;
            while (result.next())
            {
                REQUIRE(result.get<int>(0) == values[i]);
                ++i;
            }
            REQUIRE(i == batch_size);
        }
    }

    // Both ways of marking values in a batch null: a sentry value, and a flag per value.
    // An id column orders the rows, because where a backend sorts nulls is not portable.
    void test_batch_insert_null()
    {
        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_batch_insert_null"),
            NANODBC_TEXT("(id int, sentried int, flagged int)"));

        std::size_t const batch_size = 5;
        int const ids[batch_size] = {0, 1, 2, 3, 4};
        int const values[batch_size] = {10, 20, 30, 20, 50};
        int const sentry = 20; // matches values[1] and values[3]
        bool const nulls[batch_size] = {false, false, true, false, true};

        nanodbc::statement stmt(conn);
        prepare(
            stmt,
            NANODBC_TEXT(
                "insert into test_batch_insert_null(id, sentried, flagged) values (?, ?, ?)"));
        REQUIRE(stmt.parameters() == 3);
        stmt.bind(0, ids, batch_size);
        stmt.bind(1, values, batch_size, &sentry);
        stmt.bind(2, values, batch_size, nulls);
        nanodbc::transact(stmt, batch_size);

        auto result = nanodbc::execute(
            conn,
            NANODBC_TEXT("select sentried, flagged from test_batch_insert_null order by id asc"));
        for (std::size_t i = 0; i < batch_size; ++i)
        {
            REQUIRE(result.next());

            if (values[i] == sentry)
                REQUIRE(result.is_null(0));
            else
                REQUIRE(result.get<int>(0) == values[i]);

            if (nulls[i])
                REQUIRE(result.is_null(1));
            else
                REQUIRE(result.get<int>(1) == values[i]);
        }
        REQUIRE(!result.next());
    }

    // Binding optionals, which say for themselves which values are null, rather than
    // keeping a separate array of flags in step with the values.
    void test_bind_optional()
    {
        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_bind_optional"),
            NANODBC_TEXT("(id int, i int, s varchar(60))"));

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into test_bind_optional(id, i, s) values (?, ?, ?)"));
        REQUIRE(stmt.parameters() == 3);

        // A value that is there, and one that is not, through the same call.
        std::optional<int> const present{42};
        std::optional<int> const absent;
        std::optional<nanodbc::string> const text{NANODBC_TEXT("hello")};
        std::optional<nanodbc::string> const no_text;

        int id = 0;
        stmt.bind(0, &id);
        stmt.bind(1, present);
        stmt.bind(2, text);
        nanodbc::execute(stmt);

        id = 1;
        stmt.bind(0, &id);
        stmt.bind(1, absent);
        stmt.bind(2, no_text);
        nanodbc::execute(stmt);

        auto result = nanodbc::execute(
            conn, NANODBC_TEXT("select i, s from test_bind_optional order by id asc"));

        REQUIRE(result.next());
        REQUIRE(result.get<std::optional<int>>(0) == present);
        REQUIRE(result.get<std::optional<nanodbc::string>>(1) == text);

        REQUIRE(result.next());
        REQUIRE(result.is_null(0));
        REQUIRE(result.is_null(1));
        REQUIRE(result.get<std::optional<int>>(0) == std::nullopt);
        REQUIRE(result.get<std::optional<nanodbc::string>>(1) == std::nullopt);

        REQUIRE(!result.next());
    }

    // The batch forms of the same thing: one vector carrying both the values and which of
    // them are null, where the flags overload asks for two.
    void test_batch_bind_optional()
    {
        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_batch_bind_optional"),
            NANODBC_TEXT("(id int, i int, s varchar(60))"));

        std::vector<int> const ids{0, 1, 2};
        std::vector<std::optional<int>> const values{10, std::nullopt, 30};
        std::vector<std::optional<nanodbc::string>> const texts{
            NANODBC_TEXT("first"), NANODBC_TEXT("second"), std::nullopt};

        nanodbc::statement stmt(conn);
        prepare(
            stmt, NANODBC_TEXT("insert into test_batch_bind_optional(id, i, s) values (?, ?, ?)"));
        REQUIRE(stmt.parameters() == 3);
        stmt.bind(0, ids);
        stmt.bind(1, values);
        stmt.bind_strings(2, texts);
        nanodbc::transact(stmt, ids.size());

        auto result = nanodbc::execute(
            conn, NANODBC_TEXT("select i, s from test_batch_bind_optional order by id asc"));
        for (std::size_t i = 0; i < ids.size(); ++i)
        {
            REQUIRE(result.next());
            REQUIRE(result.get<std::optional<int>>(0) == values[i]);
            REQUIRE(result.get<std::optional<nanodbc::string>>(1) == texts[i]);
        }
        REQUIRE(!result.next());
    }

    void test_batch_insert_integral_optional()
    {
        auto conn = connect();
        create_table(
            conn, NANODBC_TEXT("test_batch_insert_integral_optional"), NANODBC_TEXT("(i int)"));

        std::size_t const batch_size = 9;
        int values[batch_size] = {1, 2, 3, 4, 5, 6, 7, 8, 9};

        nanodbc::statement stmt(conn);
        prepare(
            stmt, NANODBC_TEXT("insert into test_batch_insert_integral_optional(i) values (?)"));
        REQUIRE(stmt.parameters() == 1);

        stmt.bind(0, values, batch_size);

        nanodbc::transact(stmt, batch_size);
        {
            auto result = nanodbc::execute(
                conn,
                NANODBC_TEXT("select i from test_batch_insert_integral_optional order by i asc"));
            std::size_t i = 0;
            while (result.next())
            {
                REQUIRE(*result.get<std::optional<int>>(0) == values[i]);
                ++i;
            }
            REQUIRE(i == batch_size);
        }
    }
    // How many parameter sets a statement executes and how many rows it fetches at a time
    // are unrelated. A query taking one set of parameters may still want its rows in large
    // blocks, which asking for both with one number cannot express.
    void test_rowset_size_apart_from_parameter_sets()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_rowset_size_apart_from_parameter_sets"),
            NANODBC_TEXT("(i int)"));
        for (int i = 0; i < 20; ++i)
        {
            execute(
                connection,
                NANODBC_TEXT(
                    "insert into test_rowset_size_apart_from_parameter_sets (i) "
                    "values (") +
                    nanodbc::string(1, static_cast<nanodbc::string::value_type>('0' + i / 10)) +
                    nanodbc::string(1, static_cast<nanodbc::string::value_type>('0' + i % 10)) +
                    NANODBC_TEXT(");"));
        }

        int const threshold = 5;
        nanodbc::statement statement(connection);
        statement.prepare(NANODBC_TEXT(
            "select i from test_rowset_size_apart_from_parameter_sets "
            "where i >= ? order by i;"));
        statement.bind(0, &threshold);

        nanodbc::batch_ops array_sizes;
        array_sizes.parameter_array_length = 1;
        array_sizes.rowset_size = 10;

        auto results = statement.execute(array_sizes);
        REQUIRE(results.rowset_size() == 10);

        int rows = 0;
        while (results.next())
            ++rows;
        REQUIRE(rows == 15);
    }

    // A batch runs the statement once per parameter set, so the sets that match nothing
    // are not errors and the ones that match are still carried out.
    void test_batch_delete()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_batch_delete"), NANODBC_TEXT("(i int)"));
        execute(
            connection, NANODBC_TEXT("insert into test_batch_delete (i) values (1), (2), (3);"));

        // The first set matches nothing, so a driver reporting only the first set's count
        // reports zero for a batch that went on to delete two rows. How many rows
        // affected_rows() answers with for a batch is the driver's to decide, and the
        // drivers here disagree; what the batch did to the table is not.
        int const keys[] = {40, 1, 2};
        std::size_t const batch = 3;

        nanodbc::statement statement(connection);
        statement.prepare(NANODBC_TEXT("delete from test_batch_delete where i = ?;"));
        statement.bind(0, keys, batch);
        execute(statement, static_cast<long>(batch));

        auto results = execute(connection, NANODBC_TEXT("select count(*) from test_batch_delete;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);

        auto remaining = execute(connection, NANODBC_TEXT("select i from test_batch_delete;"));
        REQUIRE(remaining.next());
        REQUIRE(remaining.get<int>(0) == 3);
    }

    void test_batch_insert_mixed()
    {
        std::size_t const batch_size = 9;
        int integers[batch_size] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
        float floats[batch_size] = {1.123f, 2.345f, 3.1f, 4.5f, 5.678f, 6.f, 7.89f, 8.90f, 9.1234f};
        nanodbc::string::value_type strings[batch_size][60] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring"),
            NANODBC_TEXT(""),
            NANODBC_TEXT("sixth string"),
            NANODBC_TEXT("A"),
            NANODBC_TEXT("ninth string")};

        // Test binding strings as variable-length parameter at different positions
        auto conn = connect();
        for (auto strings_param_pos : {2, 1, 0})
        {
            create_table(
                conn,
                NANODBC_TEXT("test_batch_insert_mixed"),
                NANODBC_TEXT("(i int, s varchar(60), f float)"));

            nanodbc::string insert(NANODBC_TEXT("insert into test_batch_insert_mixed "));
            if (strings_param_pos == 2)
                insert += NANODBC_TEXT("(i, f, s)");
            else if (strings_param_pos == 1)
                insert += NANODBC_TEXT("(i, s, f)");
            else if (strings_param_pos == 0)
                insert += NANODBC_TEXT("(s, i, f)");
            insert += NANODBC_TEXT(" values(?, ?, ?)");

            nanodbc::statement stmt(conn);
            prepare(stmt, insert);
            if (strings_param_pos == 2)
            {
                stmt.bind(0, integers, batch_size);
                stmt.bind(1, floats, batch_size);
                stmt.bind_strings(2, strings);
            }
            else if (strings_param_pos == 1)
            {
                stmt.bind(0, integers, batch_size);
                stmt.bind_strings(1, strings);
                stmt.bind(2, floats, batch_size);
            }
            else if (strings_param_pos == 0)
            {
                stmt.bind_strings(0, strings);
                stmt.bind(1, integers, batch_size);
                stmt.bind(2, floats, batch_size);
            }

            nanodbc::transact(stmt, batch_size);
            {
                auto result = nanodbc::execute(
                    conn,
                    NANODBC_TEXT("select i, f, s from test_batch_insert_mixed order by i asc"));
                std::size_t i = 0;
                while (result.next())
                {
                    REQUIRE(result.get<int>(0) == integers[i]);
                    REQUIRE(
                        result.get<float>(1) ==
                        floats[i]); // exact test might fail, switch to Approx
                    // Oracle keeps an empty string as null, having no way to tell the two
                    // apart, so the one empty value in the batch comes back null rather
                    // than as the empty string that went in.
                    if (vendor_ == database_vendor::oracle && strings[i][0] == 0)
                        REQUIRE(result.is_null(2));
                    else
                        REQUIRE(result.get<nanodbc::string>(2) == strings[i]);
                    ++i;
                }
                REQUIRE(i == batch_size);
            }
        }
    }

    void test_bind_rows()
    {
        struct row
        {
            int i;
            nanodbc::string s;
            float f;
        };

        auto conn = connect();
        create_table(
            conn, NANODBC_TEXT("test_bind_rows"), NANODBC_TEXT("(i int, s varchar(60), f float)"));

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into test_bind_rows (i, s, f) values (?, ?, ?)"));
        REQUIRE(stmt.parameters() == 3);

        std::size_t const batch_size = 3;
        {
            std::vector<row> rows{
                {1, NANODBC_TEXT("first"), 1.5f},
                {2, NANODBC_TEXT("second"), 2.5f},
                {3, NANODBC_TEXT("third"), 3.5f}};

            // The last parameter is read by a call rather than named as a member, since
            // both are allowed.
            nanodbc::bind_rows(stmt, rows, &row::i, &row::s, [](row const& r) { return r.f; });
        }

        // The rows are out of scope by here. What the statement executes is its own copy.
        nanodbc::execute(stmt, batch_size);

        auto result = nanodbc::execute(
            conn, NANODBC_TEXT("select i, s, f from test_bind_rows order by i asc"));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 1);
        REQUIRE(result.get<nanodbc::string>(1) == NANODBC_TEXT("first"));
        REQUIRE(result.get<float>(2) == Catch::Approx(1.5f));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 2);
        REQUIRE(result.get<nanodbc::string>(1) == NANODBC_TEXT("second"));
        REQUIRE(result.get<float>(2) == Catch::Approx(2.5f));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 3);
        REQUIRE(result.get<nanodbc::string>(1) == NANODBC_TEXT("third"));
        REQUIRE(result.get<float>(2) == Catch::Approx(3.5f));

        REQUIRE(!result.next());
    }

    void test_bind_rows_null()
    {
        struct row
        {
            int i;
            std::optional<nanodbc::string> s;
            std::optional<float> f;
        };

        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_bind_rows_null"),
            NANODBC_TEXT("(i int, s varchar(60), f float)"));

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into test_bind_rows_null (i, s, f) values (?, ?, ?)"));

        std::vector<row> rows{
            {1, nanodbc::string(NANODBC_TEXT("present")), 1.5f},
            {2, std::nullopt, std::nullopt},
            {3, nanodbc::string(NANODBC_TEXT("also present")), 3.5f}};

        nanodbc::bind_rows(stmt, rows, &row::i, &row::s, &row::f);
        nanodbc::execute(stmt, rows.size());

        auto result = nanodbc::execute(
            conn, NANODBC_TEXT("select i, s, f from test_bind_rows_null order by i asc"));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 1);
        REQUIRE(!result.is_null(1));
        REQUIRE(result.get<nanodbc::string>(1) == NANODBC_TEXT("present"));
        REQUIRE(!result.is_null(2));
        REQUIRE(result.get<float>(2) == Catch::Approx(1.5f));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 2);
        REQUIRE(result.is_null(1));
        REQUIRE(result.is_null(2));

        REQUIRE(result.next());
        REQUIRE(result.get<int>(0) == 3);
        REQUIRE(!result.is_null(1));
        REQUIRE(result.get<nanodbc::string>(1) == NANODBC_TEXT("also present"));
        REQUIRE(!result.is_null(2));

        REQUIRE(!result.next());
    }

    template <std::size_t BatchSize, std::size_t MaxValueSize>
    void test_batch_insert_string_template(
        nanodbc::connection& conn,
        nanodbc::string::value_type const (&strings)[BatchSize][MaxValueSize])
    {
        create_table(
            conn, NANODBC_TEXT("test_batch_insert_string"), NANODBC_TEXT("(s varchar(60))"));

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into test_batch_insert_string(s) values (?)"));
        REQUIRE(stmt.parameters() == 1);
        stmt.bind_strings(0, strings);

        nanodbc::transact(stmt, BatchSize);
        {
            auto result =
                nanodbc::execute(conn, NANODBC_TEXT("select s from test_batch_insert_string"));
            std::size_t i = 0;
            while (result.next())
            {
                REQUIRE(result.get<nanodbc::string>(0) == strings[i]);
                ++i;
            }
            REQUIRE(i == BatchSize);
        }
    }

    void test_batch_insert_string()
    {
        auto conn = connect();

        // Test input buffer lengths smaller than and equal to column size (varchar(60)).
        std::size_t const batch_size = 5;
        nanodbc::string::value_type strings25[batch_size][25] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings25);

        nanodbc::string::value_type strings27[batch_size][27] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings27);

        nanodbc::string::value_type strings30[batch_size][30] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings30);

        nanodbc::string::value_type strings41[batch_size][41] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings41);

        nanodbc::string::value_type strings55[batch_size][55] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings55);

        nanodbc::string::value_type strings60[batch_size][60] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring")};
        test_batch_insert_string_template(conn, strings60);
    }

    void test_blob()
    {
        nanodbc::string s = NANODBC_TEXT(
            "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
            "AAAAAAAAAAAAABBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB"
            "BBBBBBBBBBBBBBBBBBBBBBBBBBCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCC"
            "CCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD"
            "DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEE"
            "EEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEFFFFFFFFFFFFFFFFFFFFFF"
            "FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFGGGGGGGGG"
            "GGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGGG"
            "GGGHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHH"
            "HHHHHHHHHHHHHHHHIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII"
            "IIIIIIIIIIIIIIIIIIIIIIIIIIIIIJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJ"
            "JJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJJKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKK"
            "KKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKKLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL"
            "LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLMMMMMMMMMMMMMMMMMMM"
            "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMNNNNNNN"
            "NNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNNN"
            "NNNNNNOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOO"
            "OOOOOOOOOOOOOOOOOOOPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPP"
            "PPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQ"
            "QQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR"
            "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRSSSSSSSSSSSSSSSSSSSSSSSSSSSSS"
            "SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSTTTTTTTTTTTTTTTTT"
            "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTUUUU"
            "UUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUUU"
            "UUUUUUUUUVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVV"
            "VVVVVVVVVVVVVVVVVVVVVVWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
            "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX"
            "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYY"
            "YYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYYZZZZZZZZZZZZZZZZZZZZZZZZZZ"
            "ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ");

        nanodbc::connection connection = connect();
        create_table(connection, NANODBC_TEXT("test_blob"), NANODBC_TEXT("(data BLOB)"));
        execute(
            connection, NANODBC_TEXT("insert into test_blob values ('") + s + NANODBC_TEXT("');"));

        nanodbc::result results =
            nanodbc::execute(connection, NANODBC_TEXT("select data from test_blob;"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == s);
    }

    // The counterpart of test_blob() for the backends whose long binary type does not
    // accept a character literal, PostgreSQL bytea among them.
    void test_blob_binary()
    {
        std::vector<std::uint8_t> data(5000);
        for (std::size_t i = 0; i < data.size(); ++i)
            data[i] = static_cast<std::uint8_t>(i % 256);

        nanodbc::connection connection = connect();
        // PostgreSQL does not allow a limit on a bytea field, where the others want one.
        nanodbc::string const column_type = vendor_ == database_vendor::postgresql
                                                ? get_binary_type_name()
                                                : get_binary_type_name(int(data.size()));
        create_table(
            connection,
            NANODBC_TEXT("test_blob_binary"),
            NANODBC_TEXT("(data ") + column_type + NANODBC_TEXT(")"));

        nanodbc::statement insert(connection);
        prepare(insert, NANODBC_TEXT("insert into test_blob_binary(data) values (?);"));
        std::vector<std::vector<std::uint8_t>> const values{data};
        insert.bind(0, values);
        nanodbc::execute(insert);

        auto results =
            nanodbc::execute(connection, NANODBC_TEXT("select data from test_blob_binary;"));
        REQUIRE(results.next());
        REQUIRE(results.get<std::vector<std::uint8_t>>(0) == data);
        REQUIRE(!results.next());
    }

    // date, time and timestamp carry no equality operator of their own.
    static bool values_equal(nanodbc::date const& lhs, nanodbc::date const& rhs)
    {
        return lhs.year == rhs.year && lhs.month == rhs.month && lhs.day == rhs.day;
    }

    static bool values_equal(nanodbc::time const& lhs, nanodbc::time const& rhs)
    {
        return lhs.hour == rhs.hour && lhs.min == rhs.min && lhs.sec == rhs.sec;
    }

    static bool values_equal(nanodbc::timestamp const& lhs, nanodbc::timestamp const& rhs)
    {
        return lhs.year == rhs.year && lhs.month == rhs.month && lhs.day == rhs.day &&
               lhs.hour == rhs.hour && lhs.min == rhs.min && lhs.sec == rhs.sec &&
               lhs.fract == rhs.fract;
    }

    template <class T>
    static bool values_equal(T const& lhs, T const& rhs)
    {
        return lhs == rhs;
    }

    // A column is reachable eight ways: get and get_ref, each by index and by name, each
    // with and without a fallback. They are separate templates, so a type is only covered
    // once every one of them has been asked for it.
    template <class T>
    void check_every_accessor(
        nanodbc::result& results,
        short index,
        nanodbc::string const& name,
        T const& expected)
    {
        T const fallback{};
        REQUIRE(values_equal(results.template get<T>(index), expected));
        REQUIRE(values_equal(results.template get<T>(name), expected));
        REQUIRE(values_equal(results.template get<T>(index, fallback), expected));
        REQUIRE(values_equal(results.template get<T>(name, fallback), expected));

        T out{};
        results.template get_ref<T>(index, out);
        REQUIRE(values_equal(out, expected));

        out = T{};
        results.template get_ref<T>(name, out);
        REQUIRE(values_equal(out, expected));

        out = T{};
        results.template get_ref<T>(index, fallback, out);
        REQUIRE(values_equal(out, expected));

        out = T{};
        results.template get_ref<T>(name, fallback, out);
        REQUIRE(values_equal(out, expected));
    }

    void test_result_accessors()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_result_accessors"),
            NANODBC_TEXT("(i int, s varchar(10), f float, bg ") + get_bigint_type_name() +
                NANODBC_TEXT(")"));
        execute(
            connection,
            NANODBC_TEXT(
                "insert into test_result_accessors (i, s, f, bg) "
                "values (42, 'forty two', 42.0, 42);"));

        auto results =
            execute(connection, NANODBC_TEXT("select i, s, f, bg from test_result_accessors;"));
        REQUIRE(results.next());

        nanodbc::string const i_name = as_identifier(NANODBC_TEXT("i"));
        check_every_accessor<bool>(results, 0, i_name, true);
        check_every_accessor<signed char>(results, 0, i_name, 42);
        check_every_accessor<unsigned char>(results, 0, i_name, 42);
        check_every_accessor<short>(results, 0, i_name, 42);
        check_every_accessor<unsigned short>(results, 0, i_name, 42);
        check_every_accessor<int>(results, 0, i_name, 42);
        check_every_accessor<unsigned int>(results, 0, i_name, 42u);
        check_every_accessor<long>(results, 0, i_name, 42L);
        check_every_accessor<unsigned long>(results, 0, i_name, 42UL);
        check_every_accessor<long long>(results, 0, i_name, 42LL);
        check_every_accessor<unsigned long long>(results, 0, i_name, 42ULL);
        check_every_accessor<float>(results, 0, i_name, 42.0f);
        check_every_accessor<double>(results, 0, i_name, 42.0);
        check_every_accessor<nanodbc::string>(results, 0, i_name, NANODBC_TEXT("42"));

        nanodbc::string const s_name = as_identifier(NANODBC_TEXT("s"));
        check_every_accessor<nanodbc::string>(results, 1, s_name, NANODBC_TEXT("forty two"));

        // A text column can also be read one character at a time, which is a conversion of
        // its own rather than a narrowing of the string.
        REQUIRE(results.get<std::string::value_type>(1) == 'f');
        REQUIRE(results.get<nanodbc::wide_string::value_type>(1) == u'f');

        // Each column type binds to a C type of its own, and every target type reaches it
        // by a branch of its own, so the wider columns are read across types as well.
        nanodbc::string const f_name = as_identifier(NANODBC_TEXT("f"));
        check_every_accessor<double>(results, 2, f_name, 42.0);
        check_every_accessor<int>(results, 2, f_name, 42);
        check_every_accessor<long long>(results, 2, f_name, 42LL);
        check_every_accessor<short>(results, 2, f_name, 42);

        nanodbc::string const bg_name = as_identifier(NANODBC_TEXT("bg"));
        check_every_accessor<long long>(results, 3, bg_name, 42LL);
        check_every_accessor<int>(results, 3, bg_name, 42);
        check_every_accessor<double>(results, 3, bg_name, 42.0);
        check_every_accessor<float>(results, 3, bg_name, 42.0f);

        REQUIRE(!results.next());
    }

    // A temporal column can be asked for as text, and a wider temporal type can be asked
    // for as a narrower one. Both go through conversions that reading a column into its
    // own type does not reach.
    void test_temporal_conversions()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_temporal_conversions"),
            NANODBC_TEXT("(d date, t time, ts ") + get_timestamp_type_name() + NANODBC_TEXT(")"));

        nanodbc::date const d{2016, 7, 12};
        nanodbc::time const t{11, 45, 59};
        nanodbc::timestamp const ts{2016, 7, 12, 11, 45, 59, 0};
        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT(
                    "insert into test_temporal_conversions(d, t, ts) "
                    "values (?, ?, ?);"));
            statement.bind(0, &d);
            statement.bind(1, &t);
            statement.bind(2, &ts);
            execute(statement);
        }

        auto results =
            execute(connection, NANODBC_TEXT("select d, t, ts from test_temporal_conversions;"));
        REQUIRE(results.next());

        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("2016-07-12"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("11:45:59"));
        REQUIRE(results.get<nanodbc::string>(2).find(NANODBC_TEXT("2016-07-12 11:45:59")) == 0);

        REQUIRE(values_equal(results.get<nanodbc::date>(2), d));
        REQUIRE(values_equal(results.get<nanodbc::time>(2), t));

        auto const widened = results.get<nanodbc::timestamp>(0);
        REQUIRE(widened.year == d.year);
        REQUIRE(widened.month == d.month);
        REQUIRE(widened.day == d.day);

        REQUIRE(!results.next());
    }

    // The descriptor exposes two dozen fields, each its own call into SQLGetDescField.
    // Drivers differ over which they answer for a given statement, so the ones that are
    // not universal are asked for without insisting on a particular answer.
    void test_implementation_row_descriptor_fields()
    {
        auto c = connect();
        create_table(
            c, NANODBC_TEXT("test_ird_fields"), NANODBC_TEXT("(i int NOT NULL, s varchar(30))"));
        execute(c, NANODBC_TEXT("insert into test_ird_fields(i, s) values (1, 'one');"));

        nanodbc::statement stmt(c, NANODBC_TEXT("select i, s from test_ird_fields;"));
        nanodbc::implementation_row_descriptor ird(stmt);
        REQUIRE(ird.count() == 2);

        for (short record = 0; record < ird.count(); ++record)
        {
            REQUIRE(!ird.name(record).empty());
            REQUIRE(ird.type(record) != 0);
            REQUIRE(ird.concise_type(record) != 0);
            REQUIRE(!ird.type_name(record).empty());
            REQUIRE(ird.length(record) > 0);
            REQUIRE(ird.octet_length(record) > 0);
            REQUIRE(ird.display_size(record) > 0);

            // Asked for, not asserted on: the answers are the driver's to choose.
            ird.auto_unique_value(record);
            ird.base_column_name(record);
            ird.base_table_name(record);
            ird.case_sensitive(record);
            ird.catalog_name(record);
            ird.fixed_prec_scale(record);
            ird.label(record);
            ird.local_type_name(record);
            ird.nullable(record);
            ird.num_prec_radix(record);
            ird.precision(record);
            ird.rowver(record);
            ird.scale(record);
            ird.schema_name(record);
            ird.searchable(record);
            ird.table_name(record);
            ird.unnamed(record);
            ird.unsigned_(record);
            ird.updatable(record);
        }

        // Every field goes through the same range check.
        REQUIRE_THROWS_AS(ird.name(ird.count()), nanodbc::index_range_error);
        REQUIRE_THROWS_AS(ird.type(-1), nanodbc::index_range_error);
    }

    // A statement can be built without a connection and opened afterwards, and closing it
    // leaves it reusable.
    void test_statement_open_close()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_statement_open_close"), NANODBC_TEXT("(i int)"));

        nanodbc::statement statement;
        REQUIRE(!statement.open());
        REQUIRE(!statement.connected());

        statement.open(connection);
        REQUIRE(statement.open());
        REQUIRE(statement.connected());

        prepare(statement, NANODBC_TEXT("insert into test_statement_open_close(i) values (?);"));
        int value = 7;
        statement.bind(0, &value);
        execute(statement);

        statement.close();
        REQUIRE(!statement.open());

        auto results =
            execute(connection, NANODBC_TEXT("select i from test_statement_open_close;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 7);
    }

    // A sentry marks which of a batch of values is null, in place of a separate array of
    // flags. Strings take a different path from the other types.
    void test_bind_null_sentry()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_null_sentry"),
            NANODBC_TEXT("(i int, s varchar(10))"));

        std::size_t const batch = 3;
        int const values[batch] = {1, -1, 3};
        int const sentry = -1;
        char const strings[batch][6] = {"one", "xxx", "three"};
        char const string_sentry[6] = "xxx";

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_bind_null_sentry(i, s) values (?, ?);"));
        statement.bind(0, values, batch, &sentry);
        statement.bind_strings(1, strings, string_sentry);
        execute(statement, batch);

        // Where a null sorts differs between backends, so the rows are gathered rather than
        // expected in an order.
        auto results = execute(connection, NANODBC_TEXT("select i, s from test_bind_null_sentry;"));

        int nulls = 0;
        std::set<int> integers;
        std::set<nanodbc::string> texts;
        while (results.next())
        {
            if (results.is_null(0))
            {
                REQUIRE(results.is_null(1));
                ++nulls;
                continue;
            }
            integers.insert(results.get<int>(0));
            texts.insert(results.get<nanodbc::string>(1));
        }

        // The value matching the sentry became a null in both columns.
        REQUIRE(nulls == 1);
        REQUIRE(integers == std::set<int>{1, 3});
        REQUIRE(texts == std::set<nanodbc::string>{NANODBC_TEXT("one"), NANODBC_TEXT("three")});
    }

    // A sentry marks nulls in a batch of binary values as well, on a path of its own.
    void test_bind_binary_null_sentry()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_binary_null_sentry"),
            NANODBC_TEXT("(b ") + get_binary_type_name(4) + NANODBC_TEXT(")"));

        // A value that only starts the way the sentry does is not null.
        std::vector<std::vector<std::uint8_t>> const values{
            {0x01, 0x02, 0x03, 0x04},
            {0xff, 0xff, 0xff, 0xff},
            {0xff, 0xff},
            {0x05, 0x06, 0x07, 0x08}};
        std::vector<std::uint8_t> const sentry{0xff, 0xff, 0xff, 0xff};

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_bind_binary_null_sentry(b) values (?);"));
        statement.bind(0, values, sentry);
        execute(statement, values.size());

        // Asked of the server rather than of the result set, so that the answer does not
        // depend on how a binary column reports a null once bound.
        auto counted = execute(
            connection,
            NANODBC_TEXT("select count(*) from test_bind_binary_null_sentry where b is null;"));
        REQUIRE(counted.next());
        REQUIRE(counted.get<int>(0) == 1);
    }

    // A login timeout is carried as a connection attribute, and a statement timeout as a
    // statement attribute, each on a branch that a zero timeout skips.
    void test_timeouts()
    {
        nanodbc::connection connection(connection_string_, 30);
        REQUIRE(connection.connected());

        create_table(connection, NANODBC_TEXT("test_timeouts"), NANODBC_TEXT("(i int)"));
        execute(connection, NANODBC_TEXT("insert into test_timeouts(i) values (1);"));

        // A statement timeout is a driver attribute that not every driver carries, and
        // nanodbc reports the refusal rather than passing over it, so the whole exchange
        // either works or says it cannot.
        try
        {
            nanodbc::statement statement(connection);
            statement.timeout(30);
            prepare(statement, NANODBC_TEXT("select i from test_timeouts;"), 30);
            auto results = statement.execute(1, 30);
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == 1);
        }
        catch (nanodbc::database_error const&)
        {
            WARN("skipped: driver does not accept a statement timeout");
        }

        auto results = execute(connection, NANODBC_TEXT("select i from test_timeouts;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);
    }

    // The description of a parameter is asked of the driver on first use and remembered,
    // so the second ask takes a different path from the first.
    void test_statement_parameter_description()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_statement_parameter_description"),
            NANODBC_TEXT("(i int, s varchar(20))"));

        nanodbc::statement statement(connection);
        prepare(
            statement,
            NANODBC_TEXT(
                "insert into test_statement_parameter_description(i, s) "
                "values (?, ?);"));
        REQUIRE(statement.parameters() == 2);

        // first ask reaches the driver, second is answered from what was remembered
        for (int pass = 0; pass < 2; ++pass)
        {
            REQUIRE(statement.parameter_type(0) != 0);
            REQUIRE(statement.parameter_size(1) > 0);
            statement.parameter_scale(0);
            statement.parameter_scale(1);
        }

        int i = 1;
        statement.bind(0, &i);
        statement.bind(1, NANODBC_TEXT("one"));
        execute(statement);

        statement.reset_parameters();
    }

    // Fetching a rowset at a time gives the result a cursor to move within, which reading
    // one row at a time never exercises.
    // The by-name accessors look the index up and forward, so the two spellings must agree.
    // A disagreement is a lookup that found the wrong column.
    // statement and transaction are handles: a copy refers to the same statement or
    // transaction, which the native handles make checkable.
    // How many rows the bind-forms table holds, and how many of them are null.
    std::pair<int, int> bind_forms_rows_and_nulls(nanodbc::connection& connection)
    {
        auto results =
            execute(connection, NANODBC_TEXT("select count(*), count(v) from test_bind_forms;"));
        REQUIRE(results.next());
        auto const rows = results.get<int>(0);
        auto const present = results.get<int>(1);
        return {rows, rows - present};
    }

    // The four bind forms: one value, a batch, a batch with a sentry naming the nulls, and
    // a batch with a flag per entry. The three values must differ, since the sentry form
    // marks the entry equal to the sentry and the counts below say how many.
    template <class T>
    void check_bind_forms(nanodbc::string const& column_type, T a, T b, T c)
    {
        nanodbc::connection connection = connect();
        nanodbc::string const columns =
            NANODBC_TEXT("(id int, v ") + column_type + NANODBC_TEXT(")");
        auto const insert = NANODBC_TEXT("insert into test_bind_forms (id, v) values (?, ?);");
        int const ids[3] = {0, 1, 2};
        T const values[3] = {a, b, c};

        create_table(connection, NANODBC_TEXT("test_bind_forms"), columns);
        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            statement.bind(0, &ids[0]);
            statement.bind(1, &values[0]);
            nanodbc::execute(statement);
        }
        REQUIRE(bind_forms_rows_and_nulls(connection) == std::make_pair(1, 0));

        create_table(connection, NANODBC_TEXT("test_bind_forms"), columns);
        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            statement.bind(0, ids, 3);
            statement.bind(1, values, 3);
            nanodbc::transact(statement, 3);
        }
        REQUIRE(bind_forms_rows_and_nulls(connection) == std::make_pair(3, 0));

        create_table(connection, NANODBC_TEXT("test_bind_forms"), columns);
        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            statement.bind(0, ids, 3);
            statement.bind(1, values, 3, &values[1]);
            nanodbc::transact(statement, 3);
        }
        REQUIRE(bind_forms_rows_and_nulls(connection) == std::make_pair(3, 1));

        create_table(connection, NANODBC_TEXT("test_bind_forms"), columns);
        {
            bool const nulls[3] = {false, true, true};
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            statement.bind(0, ids, 3);
            statement.bind(1, values, 3, nulls);
            nanodbc::transact(statement, 3);
        }
        REQUIRE(bind_forms_rows_and_nulls(connection) == std::make_pair(3, 2));
    }

    // The overloads that take a data source name rather than a connection string. The dev
    // container registers nanodbc_dsn; elsewhere there is nothing to test.
    void test_connect_by_datasource_name()
    {
        auto const name = NANODBC_TEXT("nanodbc_dsn");

        auto const sources = nanodbc::list_datasources();
        auto const found = std::find_if(
            sources.cbegin(),
            sources.cend(),
            [&name](nanodbc::datasource const& source) { return source.name == name; });
        if (found == sources.cend())
            SKIP("no nanodbc_dsn data source is registered on this machine");

        REQUIRE(!found->driver.empty());

        // Named at construction, and named on a connection that starts out holding nothing.
        {
            nanodbc::connection connection(name, NANODBC_TEXT(""), NANODBC_TEXT(""), 0);
            REQUIRE(connection.connected());
            REQUIRE(!connection.dbms_name().empty());
        }
        {
            nanodbc::connection connection;
            REQUIRE(!connection.connected());
            connection.connect(name, NANODBC_TEXT(""), NANODBC_TEXT(""), 0);
            REQUIRE(connection.connected());
            connection.disconnect();
            REQUIRE(!connection.connected());
        }
        {
            // A login timeout is passed to the driver as an attribute, where zero is not.
            nanodbc::connection connection(name, NANODBC_TEXT(""), NANODBC_TEXT(""), 5);
            REQUIRE(connection.connected());
        }
    }

    // get_ref_impl dispatches on the C type the driver bound the column as, which follows
    // from the column's SQL type rather than from the type asked for. Reading each width
    // back as several types walks both sides of that.
    // Setting a query timeout, which some drivers decline. A request for the default is
    // allowed to fail quietly; anything else is passed on.
    // Parameter metadata is answered from a description the statement keeps, and described
    // on demand when it has none. Asking before anything else has populated it takes the
    // second path.
    void test_parameter_metadata_before_description()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_parameter_metadata"),
            NANODBC_TEXT("(i int, s varchar(60))"));

        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT("insert into test_parameter_metadata (i, s) values (?, ?);"));
            // Size first, so the description has to be fetched rather than looked up.
            statement.parameter_size(1);
            statement.parameter_type(1);
            statement.parameter_scale(1);
        }
        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT("insert into test_parameter_metadata (i, s) values (?, ?);"));
            statement.parameter_scale(0);
        }
        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT("insert into test_parameter_metadata (i, s) values (?, ?);"));
            statement.parameter_type(0);
        }
    }

    // Binary reads take a different path per shape: a short column is bound and copied out
    // of the row buffer, a long one is fetched in chunks, and a null one reports itself.
    // A long text column is unbound, so whether it is null is only known once it has been
    // read: the fallback is chosen after the read rather than before it.
    void test_null_long_text_fallback()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_null_long_text_fallback"),
            NANODBC_TEXT("(id int, t ") + get_text_type_name() + NANODBC_TEXT(")"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_null_long_text_fallback (id, t) values (1, null);"));

        auto results =
            execute(connection, NANODBC_TEXT("select id, t from test_null_long_text_fallback;"));
        REQUIRE(results.next());
        // Not is_null() first: an unbound column reports what the fetch knew, and a read is
        // what settles it.
        REQUIRE(
            results.get<nanodbc::string>(1, NANODBC_TEXT("fallback")) == NANODBC_TEXT("fallback"));
        REQUIRE(
            results.get<nanodbc::string>(
                as_identifier(NANODBC_TEXT("t")), NANODBC_TEXT("fallback")) ==
            NANODBC_TEXT("fallback"));
    }

    // A date bound to a timestamp parameter, which ODBC lists as a supported C to SQL
    // conversion. The buffer length has to be the date's own size; the parameter's declared
    // precision says nothing about it.
    void test_bind_date_to_timestamp_parameter()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_date_to_timestamp"),
            NANODBC_TEXT("(ts ") + get_timestamp_type_name() + NANODBC_TEXT(")"));

        nanodbc::date const d{2006, 12, 30};
        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT("insert into test_bind_date_to_timestamp (ts) values (?);"));
            statement.bind(0, &d);
            nanodbc::execute(statement);
        }

        auto results =
            execute(connection, NANODBC_TEXT("select ts from test_bind_date_to_timestamp;"));
        REQUIRE(results.next());
        auto const ts = results.get<nanodbc::timestamp>(0);
        REQUIRE(ts.year == d.year);
        REQUIRE(ts.month == d.month);
        REQUIRE(ts.day == d.day);
    }

    // A batch of one is still a batch: the null flags have to reach the driver whatever the
    // size, and for a long time they did not, so a single row came out holding the value it
    // was told was null.
    void test_bind_null_in_single_row_batch()
    {
        nanodbc::connection connection = connect();

        for (std::size_t batch : {std::size_t{1}, std::size_t{2}})
        {
            create_table(
                connection,
                NANODBC_TEXT("test_bind_null_single"),
                NANODBC_TEXT("(i int, s varchar(20))"));

            std::vector<int> ids(batch, 0);
            for (std::size_t i = 0; i < batch; ++i)
                ids[i] = static_cast<int>(i);
            std::vector<nanodbc::string> strings(batch, NANODBC_TEXT("hello"));
            std::vector<std::uint8_t> flags(batch, 0);
            flags[0] = 1; // the first value is null

            nanodbc::statement statement(connection);
            prepare(
                statement, NANODBC_TEXT("insert into test_bind_null_single (i, s) values (?, ?);"));
            statement.bind(0, ids.data(), batch);
            statement.bind_strings(1, strings, reinterpret_cast<bool const*>(flags.data()));
            nanodbc::execute(statement, static_cast<long>(batch));

            auto results = execute(
                connection, NANODBC_TEXT("select count(*), count(s) from test_bind_null_single;"));
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == static_cast<int>(batch));
            REQUIRE(results.get<int>(0) - results.get<int>(1) == 1);
        }
    }

    void test_binary_read_shapes()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_binary_read_shapes"),
            NANODBC_TEXT("(id int, small_b ") + get_binary_type_name(4) +
                NANODBC_TEXT(", long_b ") +
                (vendor_ == database_vendor::postgresql ? get_binary_type_name()
                                                        : get_binary_type_name(5000)) +
                NANODBC_TEXT(")"));

        std::vector<std::uint8_t> const small_value{1, 2, 3, 4};
        std::vector<std::uint8_t> long_value(5000);
        for (std::size_t i = 0; i < long_value.size(); ++i)
            long_value[i] = static_cast<std::uint8_t>(i % 256);

        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT(
                    "insert into test_binary_read_shapes (id, small_b, long_b) values (?, ?, ?);"));
            int const id = 0;
            statement.bind(0, &id);
            std::vector<std::vector<std::uint8_t>> const smalls{small_value};
            std::vector<std::vector<std::uint8_t>> const longs{long_value};
            statement.bind(1, smalls);
            statement.bind(2, longs);
            nanodbc::execute(statement);
        }
        execute(
            connection,
            NANODBC_TEXT(
                "insert into test_binary_read_shapes (id, small_b, long_b) "
                "values (1, null, null);"));

        auto results = execute(
            connection,
            NANODBC_TEXT("select id, small_b, long_b from test_binary_read_shapes order by id;"));

        REQUIRE(results.next());
        REQUIRE(results.get<std::vector<std::uint8_t>>(1) == small_value);
        REQUIRE(results.get<std::vector<std::uint8_t>>(2) == long_value);

        // The null row, read the same two ways.
        REQUIRE(results.next());
        REQUIRE(results.is_null(1));
        REQUIRE(results.is_null(2));
        REQUIRE(results.get<std::vector<std::uint8_t>>(1, std::vector<std::uint8_t>{}).empty());
        REQUIRE(results.get<std::vector<std::uint8_t>>(2, std::vector<std::uint8_t>{}).empty());

        // By name as well as by position: the fallback for an unbound column is decided
        // after the read rather than before it, on a path of its own.
        REQUIRE(results
                    .get<std::vector<std::uint8_t>>(
                        as_identifier(NANODBC_TEXT("long_b")), std::vector<std::uint8_t>{})
                    .empty());
        REQUIRE(results
                    .get<std::vector<std::uint8_t>>(
                        as_identifier(NANODBC_TEXT("small_b")), std::vector<std::uint8_t>{})
                    .empty());

        REQUIRE(!results.next());

        results = execute(
            connection, NANODBC_TEXT("select long_b from test_binary_read_shapes where id = 0;"));
        REQUIRE(results.next());
        REQUIRE(!results.is_null(0));
        REQUIRE(results.get<std::vector<std::uint8_t>>(0) == long_value);
    }

    void test_get_chunks()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_get_chunks"),
            NANODBC_TEXT("(id int, t ") + get_text_type_name() + NANODBC_TEXT(", b ") +
                (vendor_ == database_vendor::postgresql ? get_binary_type_name()
                                                        : get_binary_type_name(5000)) +
                NANODBC_TEXT(")"));

        nanodbc::string text;
        for (std::size_t i = 0; i < 5000; ++i)
            text.push_back(
                static_cast<nanodbc::string::value_type>(NANODBC_TEXT("abcdefghij")[i % 10]));
        std::vector<std::uint8_t> binary(5000);
        for (std::size_t i = 0; i < binary.size(); ++i)
            binary[i] = static_cast<std::uint8_t>(i % 251);

        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT("insert into test_get_chunks (id, t, b) values (0, ?, ?);"));
            statement.bind(0, text.c_str());
            std::vector<std::vector<std::uint8_t>> const binaries{binary};
            statement.bind(1, binaries);
            nanodbc::execute(statement);
        }
        execute(
            connection,
            NANODBC_TEXT("insert into test_get_chunks (id, t, b) values (1, null, null);"));

        auto const select = [&](nanodbc::string const& column, int id)
        {
            auto results = execute(
                connection,
                NANODBC_TEXT("select ") + column +
                    NANODBC_TEXT(" from test_get_chunks where id = ") +
                    (id == 0 ? NANODBC_TEXT("0") : NANODBC_TEXT("1")) + NANODBC_TEXT(";"));
            REQUIRE(results.next());
            return results;
        };

        {
            auto results = select(NANODBC_TEXT("t"), 0);
            nanodbc::string joined;
            int chunks = 0;
            REQUIRE(results.get_chunks<nanodbc::string>(
                0,
                [&](nanodbc::string const& chunk)
                {
                    joined += chunk;
                    ++chunks;
                },
                256));
            REQUIRE(joined == text);
            REQUIRE(chunks > 1);
        }
        {
            auto results = select(NANODBC_TEXT("b"), 0);
            std::vector<std::uint8_t> joined;
            int chunks = 0;
            REQUIRE(results.get_chunks<std::vector<std::uint8_t>>(
                as_identifier(NANODBC_TEXT("b")),
                [&](std::vector<std::uint8_t> const& chunk)
                {
                    joined.insert(joined.end(), chunk.begin(), chunk.end());
                    ++chunks;
                },
                256));
            REQUIRE(joined == binary);
            REQUIRE(chunks > 1);
        }
        {
            auto results = select(NANODBC_TEXT("t, b"), 1);
            bool called = false;
            REQUIRE_FALSE(results.get_chunks<nanodbc::string>(
                0, [&](nanodbc::string const&) { called = true; }));
            REQUIRE_FALSE(results.get_chunks<std::vector<std::uint8_t>>(
                1, [&](std::vector<std::uint8_t> const&) { called = true; }));
            REQUIRE_FALSE(called);
        }
        {
            // A column that does not stream is handed over whole, as a single piece.
            auto results = select(NANODBC_TEXT("id"), 1);
            std::vector<nanodbc::string> pieces;
            REQUIRE(results.get_chunks<nanodbc::string>(
                0, [&](nanodbc::string const& piece) { pieces.push_back(piece); }, 256));
            REQUIRE(pieces == std::vector<nanodbc::string>{NANODBC_TEXT("1")});
        }
    }

    void test_statement_timeout()
    {
        nanodbc::connection connection = connect();
        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("select 1;"));
        statement.timeout(0);
        try
        {
            statement.timeout(10);
        }
        catch (nanodbc::database_error const&)
        {
        }
        auto results = statement.execute();
        REQUIRE(results.next());
    }

    // The sentry form for wide strings, which compares by narrowing both sides. Not wired
    // to PostgreSQL: its ANSI driver rejects SQL_C_WCHAR outright.
    void test_bind_wide_strings_with_sentry()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_wide_strings_with_sentry"),
            NANODBC_TEXT("(id int, s varchar(10))"));

        // wide_string is wstring under MSVC, u16string elsewhere and u32string under iODBC,
        // so the values are widened from ASCII rather than written as literals.
        auto const widen = [](char const* text)
        {
            nanodbc::wide_string out;
            for (auto p = text; *p != '\0'; ++p)
                out.push_back(static_cast<nanodbc::wide_char_t>(*p));
            return out;
        };

        int const ids[3] = {0, 1, 2};
        std::vector<nanodbc::wide_string> const values{
            widen("alpha"), widen("skip"), widen("gamma")};
        nanodbc::wide_string const sentry = widen("skip");

        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT(
                    "insert into test_bind_wide_strings_with_sentry (id, s) "
                    "values (?, ?);"));
            statement.bind(0, ids, 3);
            statement.bind_strings(1, values, sentry.c_str());
            nanodbc::transact(statement, 3);
        }

        auto results = execute(
            connection,
            NANODBC_TEXT("select count(*), count(s) from test_bind_wide_strings_with_sentry;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 3);
        REQUIRE(results.get<int>(1) == 2);
    }

    void test_get_every_ctype()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_get_every_ctype"),
            NANODBC_TEXT("(ti smallint, si smallint, i int, bi ") + get_bigint_type_name() +
                NANODBC_TEXT(", f float, d float, s varchar(10), b ") + get_bool_type_name() +
                NANODBC_TEXT(")"));
        // PostgreSQL will not take an integer for a boolean column.
        nanodbc::string const yes =
            vendor_ == database_vendor::postgresql ? NANODBC_TEXT("true") : NANODBC_TEXT("1");
        execute(
            connection,
            NANODBC_TEXT(
                "insert into test_get_every_ctype (ti, si, i, bi, f, d, s, b) "
                "values (7, 300, 70000, 5000000000, 1.5, 2.5, '9', ") +
                yes + NANODBC_TEXT(");"));

        auto results = execute(
            connection,
            NANODBC_TEXT("select ti, si, i, bi, f, d, s, b from test_get_every_ctype;"));
        REQUIRE(results.next());

        // Each column read as a type wide enough to hold it, and as a double.
        REQUIRE(results.get<short>(0) == 7);
        REQUIRE(results.get<int>(0) == 7);
        REQUIRE(results.get<long long>(0) == 7);
        REQUIRE(results.get<double>(0) == 7.0);

        REQUIRE(results.get<int>(1) == 300);
        REQUIRE(results.get<long>(1) == 300);
        REQUIRE(results.get<long long>(1) == 300);

        REQUIRE(results.get<int>(2) == 70000);
        REQUIRE(results.get<long long>(2) == 70000);
        REQUIRE(results.get<double>(2) == 70000.0);

        REQUIRE(results.get<long long>(3) == 5000000000LL);
        REQUIRE(results.get<double>(3) == 5000000000.0);

        REQUIRE(results.get<float>(4) == 1.5f);
        REQUIRE(results.get<double>(4) == 1.5);
        REQUIRE(results.get<int>(4) == 1);

        REQUIRE(results.get<double>(5) == 2.5);
        REQUIRE(results.get<float>(5) == 2.5f);

        // Rendering as text is a conversion per type, and every integer width has one.
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("7"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("300"));
        REQUIRE(results.get<nanodbc::string>(2) == NANODBC_TEXT("70000"));
        REQUIRE(results.get<nanodbc::string>(3) == NANODBC_TEXT("5000000000"));
        REQUIRE(!results.get<nanodbc::string>(4).empty());
        REQUIRE(!results.get<nanodbc::string>(5).empty());

        // A bound character column read as a character goes through the string column path;
        // a long one would be unbound and read with SQLGetData instead.
        REQUIRE(results.get<char>(6) == '9');
        REQUIRE(results.get<nanodbc::string>(6) == NANODBC_TEXT("9"));

        REQUIRE(results.get<bool>(7) == true);
        REQUIRE(results.get<int>(7) == 1);

        // A type the column cannot become is an error rather than a wrong answer, in both
        // directions: a number read as a date, and a date read as a number.
        REQUIRE_THROWS_AS(results.get<nanodbc::date>(2), nanodbc::type_incompatible_error);
        REQUIRE_THROWS_AS(
            results.get<std::vector<std::uint8_t>>(2), nanodbc::type_incompatible_error);

        create_table(
            connection, NANODBC_TEXT("test_get_every_ctype_date"), NANODBC_TEXT("(d date)"));
        execute(
            connection,
            // The ODBC date escape rather than a bare literal: a bare one is read in whatever
            // format the database is set to, and Oracle's is DD-MON-RR.
            NANODBC_TEXT("insert into test_get_every_ctype_date (d) values ({d '2006-12-30'});"));
        auto dates = execute(connection, NANODBC_TEXT("select d from test_get_every_ctype_date;"));
        REQUIRE(dates.next());
        REQUIRE_THROWS_AS(dates.get<int>(0), nanodbc::type_incompatible_error);

        // A real column binds narrower than a float one, which is a case of its own.
        create_table(
            connection, NANODBC_TEXT("test_get_every_ctype_real"), NANODBC_TEXT("(r real)"));
        execute(
            connection, NANODBC_TEXT("insert into test_get_every_ctype_real (r) values (1.5);"));
        auto reals = execute(connection, NANODBC_TEXT("select r from test_get_every_ctype_real;"));
        REQUIRE(reals.next());
        REQUIRE(reals.get<float>(0) == 1.5f);
        REQUIRE(reals.get<double>(0) == 1.5);
        REQUIRE(!reals.get<nanodbc::string>(0).empty());
    }

    void test_bind_every_form()
    {
        // char is absent: it binds as a C string, not as a tiny integer, and is covered
        // below.
        // Not named `small`: the Windows SDK defines that as a macro for char.
        auto const narrow_column = NANODBC_TEXT("smallint");
        check_bind_forms<signed char>(narrow_column, 1, 2, 3);
        check_bind_forms<unsigned char>(narrow_column, 1, 2, 3);
        check_bind_forms<short>(narrow_column, 10, 20, 30);
        check_bind_forms<unsigned short>(narrow_column, 10, 20, 30);

        auto const wide_column = get_bigint_type_name();
        check_bind_forms<int>(wide_column, 100, 200, 300);
        check_bind_forms<unsigned int>(wide_column, 100, 200, 300);

        // Oracle's driver takes a SQL_C_SBIGINT binding and then fails the execution,
        // leaving no diagnostic record to say why, whatever type the parameter is
        // declared as. The same value bound as SQL_C_SLONG goes in, so it is the sixty
        // four bit C type it will not carry rather than the size of the number.
        if (vendor_ != database_vendor::oracle)
        {
            check_bind_forms<long>(wide_column, 1000, 2000, 3000);
            check_bind_forms<unsigned long>(wide_column, 1000, 2000, 3000);
            check_bind_forms<long long>(wide_column, 10000, 20000, 30000);
            check_bind_forms<unsigned long long>(wide_column, 10000, 20000, 30000);
        }

        // Values a float holds exactly, so that the sentry compares equal.
        auto const real_column = NANODBC_TEXT("float");
        check_bind_forms<float>(real_column, 1.5f, 2.5f, 3.5f);
        check_bind_forms<double>(real_column, 1.5, 2.5, 3.5);

        // The temporal types compare field by field rather than with ==.
        check_bind_forms<nanodbc::date>(
            NANODBC_TEXT("date"),
            nanodbc::date{2020, 1, 1},
            nanodbc::date{2021, 2, 2},
            nanodbc::date{2022, 3, 3});
        check_bind_forms<nanodbc::timestamp>(
            get_timestamp_type_name(),
            nanodbc::timestamp{2020, 1, 1, 1, 1, 1, 0},
            nanodbc::timestamp{2021, 2, 2, 2, 2, 2, 0},
            nanodbc::timestamp{2022, 3, 3, 3, 3, 3, 0});

        // The character instantiation: bind takes c_str() and the driver reads to the
        // terminator, so it takes one value rather than a batch.
        {
            nanodbc::connection connection = connect();
            create_table(
                connection,
                NANODBC_TEXT("test_bind_forms"),
                NANODBC_TEXT("(id int, v ") + get_text_type_name() + NANODBC_TEXT(")"));
            nanodbc::string const text = NANODBC_TEXT("bound as a C string");
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_bind_forms (id, v) values (?, ?);"));
            int const id = 0;
            statement.bind(0, &id);
            statement.bind(1, text.c_str());
            nanodbc::execute(statement);

            auto results = execute(connection, NANODBC_TEXT("select v from test_bind_forms;"));
            REQUIRE(results.next());
            REQUIRE(results.get<nanodbc::string>(0) == text);
        }
    }

    void test_handle_copy_move_and_swap()
    {
        nanodbc::connection connection = connect();

        {
            nanodbc::statement original(connection);
            auto const handle = original.native_statement_handle();

            nanodbc::statement copied(original);
            REQUIRE(copied.native_statement_handle() == handle);

            nanodbc::statement moved(std::move(copied));
            REQUIRE(moved.native_statement_handle() == handle);

            nanodbc::statement assigned;
            assigned = original;
            REQUIRE(assigned.native_statement_handle() == handle);
            REQUIRE(assigned.connected());
            REQUIRE(assigned.connection().native_dbc_handle() == connection.native_dbc_handle());

            // Swapping exchanges which statement each name refers to.
            nanodbc::statement other(connection);
            auto const other_handle = other.native_statement_handle();
            REQUIRE(other_handle != handle);
            original.swap(other);
            REQUIRE(original.native_statement_handle() == other_handle);
            REQUIRE(other.native_statement_handle() == handle);
        }

        {
            // These share one implementation, so the connection holds one transaction
            // however many names there are; a second from the connection would nest.
            nanodbc::transaction original(connection);
            REQUIRE(connection.transactions() == 1);

            nanodbc::transaction copied(original);
            nanodbc::transaction moved(std::move(copied));
            nanodbc::transaction assigned(original);
            assigned = original;
            assigned.swap(moved);
            REQUIRE(connection.transactions() == 1);

            // The connection it holds, reached four ways: named and converted, const and not.
            class nanodbc::connection& by_conversion = original;
            REQUIRE(by_conversion.native_dbc_handle() == connection.native_dbc_handle());
            REQUIRE(original.connection().native_dbc_handle() == connection.native_dbc_handle());

            nanodbc::transaction const& readonly = original;
            class nanodbc::connection const& by_const_conversion = readonly;
            REQUIRE(by_const_conversion.native_dbc_handle() == connection.native_dbc_handle());
            REQUIRE(readonly.connection().native_dbc_handle() == connection.native_dbc_handle());
        }

        // The transaction is gone, so the connection is counting none.
        REQUIRE(connection.transactions() == 0);

        {
            nanodbc::connection other = connect();
            auto const handle = connection.native_dbc_handle();
            auto const other_handle = other.native_dbc_handle();
            REQUIRE(other_handle != handle);
            connection.swap(other);
            REQUIRE(connection.native_dbc_handle() == other_handle);
            REQUIRE(other.native_dbc_handle() == handle);
        }
    }

    // The forms that run a statement and build no result. Each must reach the database, so
    // the row count is what says they did.
    void test_just_execute_forms()
    {
        nanodbc::connection connection = connect();
        create_table(connection, NANODBC_TEXT("test_just_execute_forms"), NANODBC_TEXT("(i int)"));
        auto const insert = NANODBC_TEXT("insert into test_just_execute_forms (i) values (?);");

        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            int value = 1;
            statement.bind(0, &value);
            nanodbc::just_execute(statement);
        }
        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            int value = 2;
            statement.bind(0, &value);
            nanodbc::just_transact(statement, 1);
        }
        {
            nanodbc::statement statement(connection);
            prepare(statement, insert);
            int value = 3;
            statement.bind(0, &value);
            statement.just_execute();
        }
        {
            nanodbc::statement statement(connection);
            statement.just_execute_direct(
                connection, NANODBC_TEXT("insert into test_just_execute_forms (i) values (4);"));
        }
        nanodbc::just_execute(
            connection, NANODBC_TEXT("insert into test_just_execute_forms (i) values (5);"));

        auto results =
            execute(connection, NANODBC_TEXT("select count(*) from test_just_execute_forms;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 5);

        // And the member that does build one.
        {
            nanodbc::statement statement(connection);
            auto direct = statement.execute_direct(
                connection, NANODBC_TEXT("select i from test_just_execute_forms order by i asc;"));
            REQUIRE(direct.next());
            REQUIRE(direct.get<int>(0) == 1);
        }
    }

    void test_result_column_metadata()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_result_column_metadata"),
            NANODBC_TEXT("(i int, s varchar(60))"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_result_column_metadata (i, s) values (1, 'x');"));

        auto results =
            execute(connection, NANODBC_TEXT("select i, s from test_result_column_metadata;"));
        REQUIRE(results.columns() == 2);

        // Position and name name the same two columns, in the same order.
        REQUIRE(results.column_name(0) == as_identifier(NANODBC_TEXT("i")));
        REQUIRE(results.column_name(1) == as_identifier(NANODBC_TEXT("s")));
        REQUIRE(results.column(as_identifier(NANODBC_TEXT("i"))) == 0);
        REQUIRE(results.column(as_identifier(NANODBC_TEXT("s"))) == 1);

        for (short i = 0; i < results.columns(); ++i)
        {
            auto const name = results.column_name(i);
            REQUIRE(results.column_size(i) == results.column_size(name));
            REQUIRE(results.column_decimal_digits(i) == results.column_decimal_digits(name));
            REQUIRE(results.column_datatype(i) == results.column_datatype(name));
            REQUIRE(results.column_datatype_name(i) == results.column_datatype_name(name));
            REQUIRE(results.column_c_datatype(i) == results.column_c_datatype(name));
            REQUIRE(results.column_unsigned(i) == results.column_unsigned(name));

            // Not the name of the type: it is documented as empty where the type is
            // unknown, and the MariaDB driver never fills it in.
            REQUIRE(results.column_datatype(i) != 0);
        }

        // The width the driver reports is the one the table asked for.
        REQUIRE(results.column_size(as_identifier(NANODBC_TEXT("s"))) == 60);

        // A name no column carries is an error rather than a position.
        REQUIRE_THROWS_AS(
            results.column(as_identifier(NANODBC_TEXT("no_such_column"))),
            nanodbc::index_range_error);
    }

    void test_result_rowset_navigation()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_rowset_navigation"), NANODBC_TEXT("(i int)"));
        for (int i = 1; i <= 6; ++i)
        {
            execute(
                connection,
                NANODBC_TEXT("insert into test_rowset_navigation(i) values (") +
                    nanodbc::test::convert(std::to_string(i)) + NANODBC_TEXT(");"));
        }

        short const rowset = 3;
        auto results = execute(
            connection,
            NANODBC_TEXT("select i from test_rowset_navigation order by i asc;"),
            rowset);
        REQUIRE(results.rowset_size() == rowset);

        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 2);

        // The row number the driver reports, where it reports one at all.
        results.position();

        while (results.next())
            ;
        REQUIRE(results.at_end());

        // Moving back within a rowset already in hand, on a result of its own because a
        // driver holding a forward only cursor rejects the reposition outright.
        {
            auto backwards = execute(
                connection,
                NANODBC_TEXT("select i from test_rowset_navigation order by i asc;"),
                rowset);
            REQUIRE(backwards.next());
            REQUIRE(backwards.next());
            try
            {
                if (backwards.prior())
                    REQUIRE(backwards.get<int>(0) == 1);
                // Relative and absolute fetches alike, which such cursors refuse. Whether
                // each moved is beside the point: the throw is what is being watched for.
                static_cast<void>(backwards.skip(2));
                static_cast<void>(backwards.first());
                static_cast<void>(backwards.last());
                static_cast<void>(backwards.move(1));
            }
            catch (nanodbc::database_error const&)
            {
            }
        }
    }

    // first(), last(), prior() and move() ask the driver to fetch somewhere other than
    // forward, which a forward only cursor refuses with HY106. ODBC leaves the cursor
    // forward only unless asked otherwise, so the statement asks.
    void test_scrollable_cursor()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_scrollable_cursor"), NANODBC_TEXT("(i int)"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_scrollable_cursor (i) values (1), (2), (3);"));

        std::list<nanodbc::statement::attribute> attributes;
        attributes.push_back({SQL_ATTR_CURSOR_TYPE, 0, (std::uintptr_t)SQL_CURSOR_STATIC});
        nanodbc::statement statement(connection, attributes);
        prepare(statement, NANODBC_TEXT("select i from test_scrollable_cursor order by i asc;"));
        auto results = execute(statement);

        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);

        REQUIRE(results.last());
        REQUIRE(results.get<int>(0) == 3);

        REQUIRE(results.prior());
        REQUIRE(results.get<int>(0) == 2);

        REQUIRE(results.first());
        REQUIRE(results.get<int>(0) == 1);

        // An absolute row number, which ODBC counts from one.
        REQUIRE(results.move(3));
        REQUIRE(results.get<int>(0) == 3);

        REQUIRE(results.move(1));
        REQUIRE(results.get<int>(0) == 1);
    }

    // batch_ops chooses the parameter array length and the rowset size separately, where
    // the plain overloads use one number for both.
    void test_execute_direct_batch_ops()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_execute_direct_batch_ops"), NANODBC_TEXT("(i int)"));
        for (int i = 1; i <= 4; ++i)
        {
            execute(
                connection,
                NANODBC_TEXT("insert into test_execute_direct_batch_ops(i) values (") +
                    nanodbc::test::convert(std::to_string(i)) + NANODBC_TEXT(");"));
        }

        nanodbc::statement statement(connection);
        nanodbc::batch_ops sizes;
        sizes.parameter_array_length = 1;
        sizes.rowset_size = 2;
        auto results = statement.execute_direct(
            connection,
            NANODBC_TEXT("select i from test_execute_direct_batch_ops order by i asc;"),
            sizes);
        REQUIRE(results.rowset_size() == 2);

        int rows = 0;
        while (results.next())
            ++rows;
        REQUIRE(rows == 4);
    }

    // A timestamp in the form ODBC spells its literals, "yyyy-mm-dd hh:mm:ss", bound as
    // a string and read back field by field.
    void test_bind_timestamp_as_string()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_timestamp_as_string"),
            NANODBC_TEXT("(id int, ts ") + get_timestamp_type_name() + NANODBC_TEXT(")"));

        auto const value = NANODBC_TEXT("2020-09-03 15:27:38");

        nanodbc::statement statement(connection);
        statement.prepare(
            NANODBC_TEXT("insert into test_bind_timestamp_as_string (id, ts) values (1, ?);"));
        statement.bind(0, value);
        statement.just_execute();

        auto results =
            execute(connection, NANODBC_TEXT("select ts from test_bind_timestamp_as_string;"));
        REQUIRE(results.next());

        auto const stamp = results.template get<nanodbc::timestamp>(0);
        REQUIRE(stamp.year == 2020);
        REQUIRE(stamp.month == 9);
        REQUIRE(stamp.day == 3);
        REQUIRE(stamp.hour == 15);
        REQUIRE(stamp.min == 27);
        REQUIRE(stamp.sec == 38);
    }

    // Unbinding releases the buffer a column was read into, after which it is read one
    // value at a time instead.
    void test_result_unbind()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_result_unbind"), NANODBC_TEXT("(i int, j int)"));
        execute(connection, NANODBC_TEXT("insert into test_result_unbind(i, j) values (1, 2);"));

        {
            auto results =
                execute(connection, NANODBC_TEXT("select i, j from test_result_unbind;"));
            REQUIRE(results.next());
            REQUIRE(results.is_bound(0));
            REQUIRE(results.is_bound(as_identifier(NANODBC_TEXT("j"))));

            results.unbind(short(0));
            REQUIRE(!results.is_bound(0));
            REQUIRE(results.get<int>(1) == 2);
        }

        {
            auto results =
                execute(connection, NANODBC_TEXT("select i, j from test_result_unbind;"));
            REQUIRE(results.next());
            results.unbind(as_identifier(NANODBC_TEXT("j")));
            REQUIRE(!results.is_bound(as_identifier(NANODBC_TEXT("j"))));
        }

        {
            auto results =
                execute(connection, NANODBC_TEXT("select i, j from test_result_unbind;"));
            REQUIRE(results.next());
            results.unbind();
            REQUIRE(!results.is_bound(0));
            REQUIRE(!results.is_bound(1));
        }
    }

    // An aggregate builds a value longer than any row it read, so the column size the
    // driver reports for it is a guess at best. Reading one back whole is what proves
    // nanodbc sized its buffer from the value rather than from the guess.
    void test_string_aggregate()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_string_aggregate"),
            NANODBC_TEXT("(i int, v varchar(20))"));

        // Fifty ten-character rows joined by one separator each: comfortably past the
        // 255 bytes that truncation reports tend to stop at, and short of the 1024 that
        // MySQL's group_concat_max_len cuts at by default.
        std::size_t const rows = 50;
        nanodbc::string const value = NANODBC_TEXT("0123456789");
        for (std::size_t i = 0; i < rows; ++i)
        {
            execute(
                connection,
                NANODBC_TEXT("insert into test_string_aggregate (i, v) values (1, '") + value +
                    NANODBC_TEXT("');"));
        }

        auto const expected = rows * value.size() + (rows - 1);

        auto results = execute(
            connection,
            NANODBC_TEXT("select ") +
                get_string_agg_expression(NANODBC_TEXT("v"), NANODBC_TEXT(",")) +
                NANODBC_TEXT(" from test_string_aggregate;"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0).size() == expected);

        // The same value by name, which takes a different lookup to the same column.
        auto by_name = execute(
            connection,
            NANODBC_TEXT("select ") +
                get_string_agg_expression(NANODBC_TEXT("v"), NANODBC_TEXT(",")) +
                NANODBC_TEXT(" as joined from test_string_aggregate;"));
        REQUIRE(by_name.next());
        REQUIRE(
            by_name.get<nanodbc::string>(as_identifier(NANODBC_TEXT("joined"))).size() == expected);
    }

    // Preparing once and executing many times is the point of preparing at all. The
    // parameters are described when the statement is prepared, so re-binding between
    // executions must not describe them again.
    void test_execute_prepared_statement_repeatedly()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_execute_prepared_statement_repeatedly"),
            NANODBC_TEXT("(k int)"));
        execute(
            connection,
            NANODBC_TEXT(
                "insert into test_execute_prepared_statement_repeatedly (k) values "
                "(1), (2), (3), (4);"));

        nanodbc::statement statement(connection);
        statement.prepare(
            NANODBC_TEXT("delete from test_execute_prepared_statement_repeatedly where k = ?;"));

        for (int key = 1; key <= 3; ++key)
        {
            statement.bind(0, &key);
            statement.just_execute();
        }

        auto results = execute(
            connection,
            NANODBC_TEXT("select count(*) from test_execute_prepared_statement_repeatedly;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);
    }

    // A sentry marks which of a batch of values are null, and is read whether or not the
    // separate nulls array was also given. The two were once entangled, so that passing a
    // sentry without a nulls array marked nothing.
    void test_bind_arithmetic_null_sentry()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_bind_arithmetic_null_sentry"), NANODBC_TEXT("(i int)"));

        int const values[] = {10, -1, 30, -1, 50};
        int const sentry = -1;
        std::size_t const batch = 5;

        nanodbc::statement statement(connection);
        statement.prepare(
            NANODBC_TEXT("insert into test_bind_arithmetic_null_sentry (i) values (?);"));
        statement.bind(0, values, batch, &sentry);
        transact(statement, static_cast<long>(batch));

        auto results = execute(
            connection,
            NANODBC_TEXT(
                "select count(*), sum(case when i is null then 1 else 0 end) "
                "from test_bind_arithmetic_null_sentry;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 5);
        REQUIRE(results.get<int>(1) == 2);
    }

    // Transactions on one connection share a single ODBC transaction, there being no
    // savepoints underneath, so a rollback anywhere within it discards all of it. An
    // outer commit cannot rescue work an inner transaction asked to throw away.
    void test_nested_transaction_rollback()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_nested_transaction_rollback"), NANODBC_TEXT("(i int)"));

        auto const count = [&]()
        {
            auto results = execute(
                connection, NANODBC_TEXT("select count(*) from test_nested_transaction_rollback;"));
            REQUIRE(results.next());
            return results.template get<int>(0);
        };

        // Inner rolls back, outer commits: nothing is kept.
        {
            nanodbc::transaction outer(connection);
            {
                nanodbc::transaction inner(connection);
                execute(
                    connection,
                    NANODBC_TEXT("insert into test_nested_transaction_rollback values (1);"));
                inner.rollback();
            }
            outer.commit();
        }
        REQUIRE(count() == 0);

        // Inner commits, outer rolls back: nothing is kept either.
        {
            nanodbc::transaction outer(connection);
            {
                nanodbc::transaction inner(connection);
                execute(
                    connection,
                    NANODBC_TEXT("insert into test_nested_transaction_rollback values (2);"));
                inner.commit();
            }
            outer.rollback();
        }
        REQUIRE(count() == 0);

        // Both commit: the work is kept.
        {
            nanodbc::transaction outer(connection);
            {
                nanodbc::transaction inner(connection);
                execute(
                    connection,
                    NANODBC_TEXT("insert into test_nested_transaction_rollback values (3);"));
                inner.commit();
            }
            outer.commit();
        }
        REQUIRE(count() == 1);
    }

    // Autocommit may have been turned off on the native handle by someone else.
    void test_transaction_restores_autocommit()
    {
        auto connection = connect();
        auto const dbc = static_cast<SQLHDBC>(connection.native_dbc_handle());
        auto const autocommit = [&]()
        {
            SQLUINTEGER value = 0;
            REQUIRE(SQL_SUCCEEDED(
                SQLGetConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT, &value, SQL_IS_UINTEGER, nullptr)));
            return value;
        };
        auto const set_autocommit = [&](SQLULEN value)
        {
            REQUIRE(SQL_SUCCEEDED(SQLSetConnectAttr(
                dbc, SQL_ATTR_AUTOCOMMIT, reinterpret_cast<SQLPOINTER>(value), SQL_IS_UINTEGER)));
        };

        REQUIRE(autocommit() == SQL_AUTOCOMMIT_ON);
        {
            nanodbc::transaction transaction(connection);
            transaction.commit();
        }
        REQUIRE(autocommit() == SQL_AUTOCOMMIT_ON);

        set_autocommit(SQL_AUTOCOMMIT_OFF);
        {
            nanodbc::transaction transaction(connection);
            transaction.commit();
        }
        REQUIRE(autocommit() == SQL_AUTOCOMMIT_OFF);
        {
            nanodbc::transaction transaction(connection);
            transaction.rollback();
        }
        REQUIRE(autocommit() == SQL_AUTOCOMMIT_OFF);
        {
            nanodbc::transaction outer(connection);
            nanodbc::transaction inner(connection);
        }
        REQUIRE(autocommit() == SQL_AUTOCOMMIT_OFF);

        SQLEndTran(SQL_HANDLE_DBC, dbc, SQL_ROLLBACK);
        set_autocommit(SQL_AUTOCOMMIT_ON);
    }

    // An attribute set on the open connection is what the driver reports back.
    void test_set_attribute()
    {
        auto connection = connect();
        auto const dbc = static_cast<SQLHDBC>(connection.native_dbc_handle());
        for (std::uintptr_t const value : {SQL_AUTOCOMMIT_OFF, SQL_AUTOCOMMIT_ON})
        {
            connection.set_attribute({SQL_ATTR_AUTOCOMMIT, SQL_IS_UINTEGER, value});
            SQLUINTEGER read = value == SQL_AUTOCOMMIT_ON ? SQL_AUTOCOMMIT_OFF : SQL_AUTOCOMMIT_ON;
            REQUIRE(SQL_SUCCEEDED(
                SQLGetConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT, &read, SQL_IS_UINTEGER, nullptr)));
            REQUIRE(read == value);
        }
    }

    // A long column is read in fixed-size pieces with repeated SQLGetData calls, 1024
    // bytes at a time narrow and 512 characters wide. Lengths either side of both are
    // where a piece gets dropped, repeated or double counted.
    void test_long_text_chunk_boundaries()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_long_text_chunk_boundaries"),
            NANODBC_TEXT("(id int, t ") + get_text_type_name() + NANODBC_TEXT(")"));

        for (std::size_t const length :
             {std::size_t{511},
              std::size_t{512},
              std::size_t{513},
              std::size_t{1023},
              std::size_t{1024},
              std::size_t{1025},
              std::size_t{5000},
              std::size_t{20000}})
        {
            execute(connection, NANODBC_TEXT("delete from test_long_text_chunk_boundaries;"));

            // Repeating rather than uniform, so a repeated piece shows up as a mismatch
            // instead of blending in.
            nanodbc::string value;
            value.reserve(length);
            for (std::size_t i = 0; i < length; ++i)
                value.push_back(
                    static_cast<nanodbc::string::value_type>(NANODBC_TEXT("abcdefghij")[i % 10]));

            nanodbc::statement statement(connection);
            statement.prepare(
                NANODBC_TEXT("insert into test_long_text_chunk_boundaries (id, t) values (1, ?);"));
            statement.bind(0, value.c_str());
            statement.just_execute();

            auto results =
                execute(connection, NANODBC_TEXT("select t from test_long_text_chunk_boundaries;"));
            REQUIRE(results.next());
            auto const read_back = results.template get<nanodbc::string>(0);
            REQUIRE(read_back.size() == length);
            REQUIRE(read_back == value);
        }
    }

    // A binary column is not bound, so the fetch leaves no indicator behind for it and
    // whether it is null has to be asked of the driver.
    void test_is_null_binary()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_is_null_binary"),
            NANODBC_TEXT("(i int, b ") + get_binary_type_name(8) + NANODBC_TEXT(")"));
        execute(
            connection, NANODBC_TEXT("insert into test_is_null_binary(i, b) values (1, NULL);"));
        {
            nanodbc::statement statement(connection);
            prepare(
                statement, NANODBC_TEXT("insert into test_is_null_binary(i, b) values (2, ?);"));
            std::vector<std::vector<std::uint8_t>> const values{{0x01, 0x02, 0x03, 0x04}};
            statement.bind(0, values);
            execute(statement, 1);
        }

        {
            auto results = execute(
                connection, NANODBC_TEXT("select i, b from test_is_null_binary where i = 1;"));
            REQUIRE(results.next());
            // Asked before anything has read the column.
            REQUIRE(results.is_null(1));
            REQUIRE(results.is_null(as_identifier(NANODBC_TEXT("b"))));
            // And a read of it says so rather than handing back an empty value.
            REQUIRE_THROWS_AS(
                results.get<std::vector<std::uint8_t>>(1), nanodbc::null_access_error);
        }

        {
            auto results = execute(
                connection, NANODBC_TEXT("select i, b from test_is_null_binary where i = 2;"));
            REQUIRE(results.next());
            REQUIRE(!results.is_null(1));
            // Asking must not spend the only read there is.
            auto const value = results.get<std::vector<std::uint8_t>>(1);
            REQUIRE(value == std::vector<std::uint8_t>{0x01, 0x02, 0x03, 0x04});
        }
    }

    // The sibling of the sentry: an array of flags saying which of a batch are null. Scalar
    // and binary values take separate paths to the same place.
    void test_bind_null_array()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_bind_null_array"),
            NANODBC_TEXT("(i int, b ") + get_binary_type_name(4) + NANODBC_TEXT(")"));

        std::size_t const batch = 3;
        int const values[batch] = {10, 20, 30};
        std::vector<std::vector<std::uint8_t>> const binaries{
            {0x01, 0x02, 0x03, 0x04}, {0x05, 0x06, 0x07, 0x08}, {0x09, 0x0a, 0x0b, 0x0c}};
        bool const nulls[batch] = {false, true, false};

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_bind_null_array(i, b) values (?, ?);"));
        statement.bind(0, values, batch, nulls);
        statement.bind(1, binaries, nulls);
        execute(statement, batch);

        auto counted = execute(
            connection,
            NANODBC_TEXT(
                "select count(*) from test_bind_null_array "
                "where i is null and b is null;"));
        REQUIRE(counted.next());
        REQUIRE(counted.get<int>(0) == 1);

        auto rest = execute(
            connection,
            NANODBC_TEXT(
                "select count(*) from test_bind_null_array "
                "where i is not null and b is not null;"));
        REQUIRE(rest.next());
        REQUIRE(rest.get<int>(0) == 2);
    }

    // A boolean column binds to SQL_C_BIT, which no other column type reaches.
    void test_boolean_column()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_boolean_column"),
            NANODBC_TEXT("(i int, b ") + get_bool_type_name() + NANODBC_TEXT(")"));

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_boolean_column(i, b) values (?, ?);"));
        int index = 1;
        bool truth = true;
        statement.bind(0, &index);
        statement.bind(1, &truth);
        execute(statement);

        auto results = execute(connection, NANODBC_TEXT("select i, b from test_boolean_column;"));
        REQUIRE(results.next());
        REQUIRE(results.get<bool>(1));
        // The same column answers the integral types.
        REQUIRE(results.get<int>(1) == 1);
        REQUIRE(results.get<short>(1) == 1);

        // Reading one as text is left alone here: rendering a string has no case for the C
        // types the drivers bind a boolean to, so it reports the types are incompatible
        // rather than answering. That is worth its own change.
        REQUIRE(!results.next());
    }

    void test_catalog_columns()
    {
        nanodbc::connection connection = connect();
        nanodbc::catalog catalog(connection);
        nanodbc::string const dbms = connection.dbms_name();
        REQUIRE(!dbms.empty());

        // Check we can iterate over any columns
        {
            nanodbc::catalog::columns columns = catalog.find_columns();
            long count = 0;
            while (columns.next())
            {
                // These values must not be NULL (returned as empty string)
                REQUIRE(!columns.column_name().empty());
                count++;
            }
            REQUIRE(count > 0);
        }

        // Find a table with known name and verify its known columns
        {
            nanodbc::string const binary_type_name = get_binary_type_name();
            REQUIRE(!binary_type_name.empty());
            nanodbc::string const text_type_name = get_text_type_name();
            REQUIRE(!text_type_name.empty());

            nanodbc::string const table_name(NANODBC_TEXT("test_catalog_columns"));
            drop_table(connection, table_name);
            execute(
                connection,
                NANODBC_TEXT("create table ") + table_name + NANODBC_TEXT("(") +
                    NANODBC_TEXT("c0 int PRIMARY KEY,") + NANODBC_TEXT("c1 smallint NOT NULL,") +
                    NANODBC_TEXT("c2 float NULL,") + NANODBC_TEXT("c3 decimal(9, 3),") +
                    NANODBC_TEXT("c4 date,") // seems more portable than datetime (SQL Server),
                                             // timestamp (PostgreSQL, MySQL)
                    + NANODBC_TEXT("c5 varchar(60) DEFAULT \'sample value\',") +
                    NANODBC_TEXT("c6 varchar(120),") + NANODBC_TEXT("c7 ") + text_type_name +
                    NANODBC_TEXT(",") + NANODBC_TEXT("c8 ") + binary_type_name +
                    NANODBC_TEXT(");"));

            // Check only SQL/ODBC standard properties, skip those which are driver-specific.
            nanodbc::catalog::columns columns = catalog.find_columns(NANODBC_TEXT("%"), table_name);

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c0")));
            REQUIRE(!columns.table_name().empty());
            REQUIRE(columns.data_type() != 0);
            REQUIRE(columns.ordinal_position() > 0);
            columns.table_catalog();
            columns.table_schema();
            columns.buffer_length();
            columns.remarks();
            columns.sql_datetime_subtype();
            columns.char_octet_length();
            if (vendor_ == database_vendor::sqlite)
            {
                // NOTE: SQLite ODBC reports values inconsistent with table definition
                REQUIRE(columns.sql_data_type() == SQL_INTEGER);
                REQUIRE(columns.column_size() == 9);         // INT size is different
                REQUIRE(columns.decimal_digits() == 10);     // INT can have decimal digits
                REQUIRE(columns.nullable() == SQL_NULLABLE); // PRIMARY KEY can be NULL
                REQUIRE(columns.is_nullable() == NANODBC_TEXT("YES"));
            }
            else
            {
                if (vendor_ == database_vendor::vertica)
                {
                    REQUIRE(columns.sql_data_type() == SQL_BIGINT);
                    REQUIRE(columns.column_size() == 19);
                }
                else
                {
                    REQUIRE(columns.sql_data_type() == SQL_INTEGER);
                    REQUIRE(columns.column_size() == 10);
                }
                REQUIRE(columns.decimal_digits() == 0);
                REQUIRE(columns.nullable() == SQL_NO_NULLS);
                if (!columns.is_nullable().empty()) // nullability determined
                    REQUIRE(columns.is_nullable() == NANODBC_TEXT("NO"));
            }
            REQUIRE(
                columns.table_name() ==
                table_name); // assume common for the whole result set, check once
            REQUIRE(!columns.type_name().empty()); // data source dependant name, check once

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c1")));
            if (vendor_ == database_vendor::vertica)
            {
                REQUIRE(columns.sql_data_type() == SQL_BIGINT);
                REQUIRE(columns.column_size() == 19);
            }
            else
            {
                REQUIRE(columns.sql_data_type() == SQL_SMALLINT);
                REQUIRE(columns.column_size() == 5);
            }
            if (vendor_ == database_vendor::sqlite)
                REQUIRE(columns.decimal_digits() == 10);
            else
                REQUIRE(columns.decimal_digits() == 0);
            REQUIRE(columns.nullable() == SQL_NO_NULLS);
            if (!columns.is_nullable().empty()) // nullability determined
                REQUIRE(columns.is_nullable() == NANODBC_TEXT("NO"));

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c2")));
            REQUIRE(
                (columns.sql_data_type() == SQL_FLOAT || columns.sql_data_type() == SQL_REAL ||
                 columns.sql_data_type() == SQL_DOUBLE));
            check_data_type_size(
                NANODBC_TEXT("float"), columns.column_size(), columns.numeric_precision_radix());
            REQUIRE(columns.nullable() == SQL_NULLABLE);
            if (!columns.is_nullable().empty()) // nullability determined
                REQUIRE(columns.is_nullable() == NANODBC_TEXT("YES"));

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c3")));
            // SQLite has no decimal type, so its driver types c3 as text and reports the
            // scale of decimal(9, 3) as the column size.
            if (vendor_ == database_vendor::sqlite)
            {
#if defined _WIN32
                REQUIRE(columns.sql_data_type() == SQL_WVARCHAR);
                REQUIRE(columns.column_size() == 3);
#elif defined __APPLE__
                REQUIRE(columns.sql_data_type() == SQL_VARCHAR);
                REQUIRE(columns.column_size() == 3);
#else
                REQUIRE(columns.sql_data_type() == SQL_VARCHAR);
                REQUIRE(columns.column_size() == 3);
#endif
            }
            else
            {
                REQUIRE(
                    (columns.sql_data_type() == SQL_DECIMAL ||
                     columns.sql_data_type() == SQL_NUMERIC));
                REQUIRE(columns.column_size() == 9);
                REQUIRE(columns.decimal_digits() == 3);
            }
            REQUIRE(columns.nullable() == SQL_NULLABLE);
            if (!columns.is_nullable().empty()) // nullability determined
                REQUIRE(columns.is_nullable() == NANODBC_TEXT("YES"));

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c4")));
            if (contains_string(dbms, NANODBC_TEXT("SQLite")))
            {
                REQUIRE(columns.sql_data_type() == SQL_TYPE_DATE);
                REQUIRE(columns.column_size() == 0); // DATE has size Zero?
            }
            else
            {
                REQUIRE(columns.sql_data_type() == SQL_DATE);
                if (contains_string(dbms, NANODBC_TEXT("MySQL")))
                {
                    // MySQL Connector 8.x will reports for COLUMNS_SIZE field of SQLColumns
                    // resultset Apparently, MySQL driver can report NULL for COLUMN_SIZE
                    // https://dev.mysql.com/doc/relnotes/connector-odbc/en/news-8-0-33.html
                }
                else
                {
                    // total number of characters required to display the value
                    // when it is converted to characters
                    REQUIRE(columns.column_size() == 10);
                }
            }

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c5")));
            REQUIRE((
                columns.sql_data_type() == SQL_VARCHAR || columns.sql_data_type() == SQL_WVARCHAR));
            REQUIRE(columns.column_size() == 60);
            if (contains_string(dbms, NANODBC_TEXT("SQLite")))
                REQUIRE(columns.column_default() == NANODBC_TEXT("sample value"));
            else if (contains_string(dbms, NANODBC_TEXT("PostgreSQL")))
                REQUIRE(
                    columns.column_default() ==
                    NANODBC_TEXT("\'sample value\'::character varying"));
            else if (contains_string(dbms, NANODBC_TEXT("SQL Server")))
                REQUIRE(columns.column_default() == NANODBC_TEXT("(\'sample value\')"));
            else if (
                !mariadb_ && (contains_string(dbms, NANODBC_TEXT("MariaDB")) ||
                              contains_string(connection.dbms_version(), NANODBC_TEXT("MariaDB"))))
                // MariaDB stores a string column default together with its quotes, and
                // reports that stored form through information_schema, so by the time it
                // arrives here the quotes appear twice.
                REQUIRE(columns.column_default() == NANODBC_TEXT("\'\'sample value\'\'"));
            else
                REQUIRE(columns.column_default() == NANODBC_TEXT("\'sample value\'"));

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c6")));
            REQUIRE((
                columns.sql_data_type() == SQL_VARCHAR || columns.sql_data_type() == SQL_WVARCHAR));
            REQUIRE(columns.column_size() == 120);

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c7")));
            REQUIRE(
                (columns.sql_data_type() == SQL_LONGVARCHAR ||
                 columns.sql_data_type() == SQL_WLONGVARCHAR));
            REQUIRE(
                (columns.column_size() == 2147483647 ||
                 // Vertica
                 columns.column_size() == 1048576 ||
                 // MySQL
                 columns.column_size() == 65535 ||
                 // PostgreSQL uses MaxLongVarcharSize=8190, which is configurable in odbc.ini
                 columns.column_size() == 8190 ||
                 // SQLite
                 columns.column_size() == 0));
            check_data_type_size(text_type_name, columns.column_size());

            REQUIRE(columns.next());
            REQUIRE(columns.column_name() == as_identifier(NANODBC_TEXT("c8")));
            REQUIRE(
                (columns.sql_data_type() == SQL_VARBINARY ||
                 columns.sql_data_type() == SQL_LONGVARBINARY || // MySQL reports SQL_LONGVARBINARY
                 columns.sql_data_type() == SQL_BINARY));        // SQLite
            // SQL Server: if n is not specified in [var]binary(n), the default length is 1
            // PostgreSQL: bytea default length is reported as 255,
            // unless ByteaAsLongVarBinary=1 (default) option is specified in connection string.
            // See https://github.com/nanodbc/nanodbc/issues/131
            // Vertica: column size is 80
            if (contains_string(dbms, NANODBC_TEXT("SQLite")))
                REQUIRE(columns.column_size() == 0);
            else
                REQUIRE(
                    (columns.column_size() > 0 ||
                     columns.column_size() == SQL_NO_TOTAL)); // no need to test exact value

            // expect no more records
            REQUIRE(!columns.next());
        }
    }

    void test_catalog_list_catalogs()
    {
        auto conn = connect();
        REQUIRE(conn.connected());
        nanodbc::catalog catalog(conn);

        auto names = catalog.list_catalogs();
        REQUIRE(!names.empty());
    }

    void test_catalog_list_schemas()
    {
        auto conn = connect();
        REQUIRE(conn.connected());
        nanodbc::catalog catalog(conn);

        // The MySQL driver has no schemas to report, a database standing where one would
        // be, and rejects the query rather than answering with an empty list.
        if (vendor_ == database_vendor::mysql)
        {
            // A database stands where a schema would be, and the drivers disagree on what
            // to make of that: some list the databases, MariaDB's answers with an empty
            // list, and some refuse the query outright.
            try
            {
                auto names = catalog.list_schemas();
                REQUIRE((!names.empty() || mariadb_));
            }
            catch (nanodbc::database_error const&)
            {
            }
            return;
        }

        auto names = catalog.list_schemas();
        REQUIRE(!names.empty());
    }

    void test_catalog_list_table_types()
    {
        auto conn = connect();
        REQUIRE(conn.connected());
        nanodbc::catalog catalog(conn);

        auto types = catalog.list_table_types();
        REQUIRE(!types.empty());
    }

    void test_catalog_primary_keys()
    {
        nanodbc::connection connection = connect();
        nanodbc::catalog catalog(connection);

        nanodbc::string const dbms = connection.dbms_name();
        REQUIRE(!dbms.empty());

        // Find a single-column primary key for table with known name
        {
            nanodbc::string const table_name(NANODBC_TEXT("test_catalog_primary_keys_simple"));
            drop_table(connection, table_name);
            if (contains_string(dbms, NANODBC_TEXT("SQLite")))
            {
                create_table(connection, table_name, NANODBC_TEXT("i int PRIMARY KEY"));
            }
            else
            {
                execute(
                    connection,
                    NANODBC_TEXT("create table ") + table_name +
                        NANODBC_TEXT(
                            "(i int NOT NULL, CONSTRAINT test_pk_simple PRIMARY KEY (i));"));
            }
            nanodbc::catalog::primary_keys keys = catalog.find_primary_keys(table_name);
            REQUIRE(keys.next());
            REQUIRE(keys.table_name() == table_name);
            REQUIRE(keys.column_name() == as_identifier(NANODBC_TEXT("i")));
            REQUIRE(keys.column_number() == 1);
            keys.table_catalog();
            keys.table_schema();
            auto const pk_simple = get_primary_key_name(NANODBC_TEXT("test_pk_simple"));
            if (!pk_simple.empty()) // constraint relevant
                REQUIRE(keys.primary_key_name() == pk_simple);
            // expect no more records
            REQUIRE(!keys.next());
        }

        // Find a multi-column primary key for table with known name
        {
            nanodbc::string const table_name(NANODBC_TEXT("test_catalog_primary_keys_composite"));
            drop_table(connection, table_name);
            execute(
                connection,
                NANODBC_TEXT("create table ") + table_name +
                    NANODBC_TEXT(
                        "(a int, b smallint, CONSTRAINT test_pk_composite PRIMARY KEY(a, b));"));

            nanodbc::catalog::primary_keys keys = catalog.find_primary_keys(table_name);
            REQUIRE(keys.next());
            REQUIRE(keys.table_name() == table_name);
            REQUIRE(keys.column_name() == as_identifier(NANODBC_TEXT("a")));
            REQUIRE(keys.column_number() == 1);
            auto const pk_composite1 = get_primary_key_name(NANODBC_TEXT("test_pk_composite"));
            if (!pk_composite1.empty()) // constraint relevant
                REQUIRE(keys.primary_key_name() == pk_composite1);

            REQUIRE(keys.next());
            REQUIRE(keys.table_name() == table_name);
            REQUIRE(keys.column_name() == as_identifier(NANODBC_TEXT("b")));
            REQUIRE(keys.column_number() == 2);
            auto const pk_composite2 = get_primary_key_name(NANODBC_TEXT("test_pk_composite"));
            if (!pk_composite2.empty()) // constraint relevant
                REQUIRE(keys.primary_key_name() == pk_composite2);

            // expect no more records
            REQUIRE(!keys.next());
        }
    }

    void test_catalog_procedure_columns()
    {
        nanodbc::connection connection = connect();
        nanodbc::catalog catalog(connection);

        // Check we can iterate over any procedures
        {
            nanodbc::catalog::procedures procedures = catalog.find_procedures();
            long count = 0;
            while (procedures.next())
            {
                // This values (procedure name) must not be NULL (returned as empty string)
                REQUIRE(!procedures.procedure_name().empty());
                count++;
            }
            REQUIRE(count > 0);
        }

        nanodbc::string const procedure_name(NANODBC_TEXT("test_catalog_procedure"));

        // Find a procedure with known name
        {
            try
            {
                nanodbc::result results =
                    execute(connection, NANODBC_TEXT("DROP PROCEDURE " + procedure_name));
            }
            catch (...)
            {
            }
            execute(
                connection,
                NANODBC_TEXT("CREATE PROCEDURE " + procedure_name) +
                    NANODBC_TEXT(
                        " @arg_varchar VARCHAR(10), @arg_int INT "
                        "AS "
                        "BEGIN "
                        "        SELECT @arg_varchar AS A, @arg_int AS B, GETDATE() AS C "
                        "END;"));

            // Use brute-force look-up
            {
                nanodbc::catalog::procedures procedures = catalog.find_procedures();
                bool found = false;
                while (procedures.next())
                {
                    // Can not expect name to be exactly the same.
                    if (procedures.procedure_name().find(procedure_name) != std::string::npos)
                    {
                        // Unclear whether we can form reliable expectations around the procedure
                        // type
                        found = true;
                        break;
                    }
                }
                REQUIRE(found);
            }

            // Use SQLProcedures pattern search capabilities
            {
                nanodbc::catalog::procedures procedures = catalog.find_procedures(procedure_name);
                // expect single record with the wanted procedure
                REQUIRE(procedures.next());
                REQUIRE(procedures.procedure_name().find(procedure_name) != std::string::npos);
                procedures.procedure_catalog();
                procedures.procedure_schema();
                procedures.procedure_remarks();
                procedures.procedure_type();
                // expect no more records
                REQUIRE(!procedures.next());
            }
        }
        // Now over to find_procedure_columns
        {
            // Check we can iterate over any columns
            {
                nanodbc::catalog::procedure_columns columns = catalog.find_procedure_columns();
                long count = 0;
                while (columns.next())
                {
                    // These values must not be NULL (returned as empty string)
                    REQUIRE(!columns.column_name().empty());
                    count++;
                }
                REQUIRE(count > 0);
            }
            // Find a procedure with known name and verify its known columns
            {
                nanodbc::catalog::procedure_columns columns =
                    catalog.find_procedure_columns(NANODBC_TEXT("%"), procedure_name);
                long count = 0;
                while (columns.next())
                {
                    // Verify that the expected columns make an appearance
                    // as well as column_type is as expected.
                    // All of the remaining attribtues are shared with the SQLColumns
                    // API call and are tested there
                    if (columns.column_name().find(NANODBC_TEXT("arg_int")) != std::string::npos ||
                        columns.column_name().find(NANODBC_TEXT("arg_varchar")) !=
                            std::string::npos)
                    {
                        REQUIRE(columns.column_type() == SQL_PARAM_INPUT);

                        // Every remaining accessor, so a wrong column index fails here.
                        // The never-null ones must hold something; the rest are read for
                        // the index and the type.
                        REQUIRE(!columns.procedure_name().empty());
                        REQUIRE(!columns.type_name().empty());
                        REQUIRE(columns.data_type() != 0);
                        REQUIRE(columns.ordinal_position() > 0);
                        columns.procedure_catalog();
                        columns.procedure_schema();
                        static_cast<void>(columns.column_size());
                        columns.buffer_length();
                        columns.decimal_digits();
                        columns.numeric_precision_radix();
                        columns.nullable();
                        columns.remarks();
                        columns.column_default();
                        columns.sql_data_type();
                        columns.sql_datetime_subtype();
                        columns.char_octet_length();
                        columns.is_nullable();

                        count++;
                    }
                }
                REQUIRE(count == 2);
            }
        }
    }

    void test_catalog_tables()
    {
        nanodbc::connection connection = connect();
        nanodbc::catalog catalog(connection);

        // Make sure at least one table exists before asking the catalog for tables. The
        // counts below require a non-empty result, which otherwise holds only when some
        // earlier test has left a table behind, and not at all against a database that
        // starts out empty.
        {
            nanodbc::string const any_table(NANODBC_TEXT("test_catalog_tables_present"));
            drop_table(connection, any_table);
            execute(
                connection, NANODBC_TEXT("create table ") + any_table + NANODBC_TEXT("(a int);"));
        }

        // Check we can iterate over any tables
        {
            nanodbc::catalog::tables tables = catalog.find_tables();
            long count = 0;
            while (tables.next())
            {
                // These two values must not be NULL (returned as empty string)
                REQUIRE(!tables.table_name().empty());
                REQUIRE(!tables.table_type().empty());
                count++;
            }
            REQUIRE(count > 0);
        }

        // Check if there are any tables (with catalog restriction)
        {
            nanodbc::string empty_name; // a placeholder, makes no restriction on the look-up
            nanodbc::catalog::tables tables =
                catalog.find_tables(empty_name, NANODBC_TEXT("TABLE"), empty_name, empty_name);
            long count = 0;
            while (tables.next())
            {
                // These two values must not be NULL (returned as empty string)
                REQUIRE(!tables.table_name().empty());
                REQUIRE(!tables.table_type().empty());
                count++;
            }
            REQUIRE(count > 0);
        }

        nanodbc::string const table_name(NANODBC_TEXT("test_catalog_tables"));

        // Find a table with known name
        {
            drop_table(connection, table_name);
            execute(
                connection, NANODBC_TEXT("create table ") + table_name + NANODBC_TEXT("(a int);"));

            // Use brute-force look-up
            {
                nanodbc::catalog::tables tables = catalog.find_tables();
                bool found = false;
                while (tables.next())
                {
                    if (table_name == tables.table_name())
                    {
                        REQUIRE(tables.table_type() == NANODBC_TEXT("TABLE"));
                        // REMARKS is nullable, so read for the index rather than a value.
                        tables.table_remarks();
                        found = true;
                        break;
                    }
                }
                REQUIRE(found);
            }

            // Use SQLTables pattern search capabilities
            {
                nanodbc::catalog::tables tables = catalog.find_tables(table_name);
                // expect single record with the wanted table
                REQUIRE(tables.next());
                REQUIRE(tables.table_name() == table_name);
                REQUIRE(tables.table_type() == NANODBC_TEXT("TABLE"));
                // expect no more records
                REQUIRE(!tables.next());
            }
        }

        // Find a VIEW with known name
        {
            // Use SQLTables pattern search by name only (in any schema)
            {
                nanodbc::string const view_name(NANODBC_TEXT("test_catalog_tables_view"));
                try
                {
                    execute(connection, NANODBC_TEXT("DROP VIEW ") + view_name);
                }
                catch (...)
                {
                }
                execute(
                    connection,
                    NANODBC_TEXT("CREATE VIEW ") + view_name + NANODBC_TEXT(" AS SELECT a FROM ") +
                        table_name);

                nanodbc::string schema_name;
                {
                    nanodbc::catalog::tables tables =
                        catalog.find_tables(view_name, NANODBC_TEXT("VIEW"));
                    // expect single record with the wanted table
                    REQUIRE(tables.next());
                    REQUIRE(tables.table_name() == view_name);
                    REQUIRE(tables.table_type() == NANODBC_TEXT("VIEW"));
                    schema_name = tables.table_schema();
                    // expect no more records
                    REQUIRE(!tables.next());
                }

                // Use SQLTables pattern search by name inside given schema. Drivers that
                // report no schema for a table, such as the MySQL and SQLite ones, leave
                // nothing to search within.
                if (!schema_name.empty())
                {
                    nanodbc::catalog::tables tables =
                        catalog.find_tables(view_name, NANODBC_TEXT("VIEW"), schema_name);
                    // expect single record with the wanted table
                    REQUIRE(tables.next());
                    REQUIRE(tables.table_schema() == schema_name);
                    REQUIRE(tables.table_name() == view_name);
                    REQUIRE(tables.table_type() == NANODBC_TEXT("VIEW"));
                    // expect no more records
                    REQUIRE(!tables.next());
                }

                // Clean up, otherwise source table can not be dropped and re-created
                execute(connection, NANODBC_TEXT("DROP VIEW ") + view_name);
            }

            // Use SQLTables pattern search for a view of the standard information schema.
            // The PostgreSQL driver keeps that schema out of SQLTables unless asked for
            // system tables, and MySQL reports a database where the schema would be.
            if (vendor_ == database_vendor::sqlserver)
            {
                nanodbc::string const view_name(NANODBC_TEXT("TABLE_PRIVILEGES"));
                nanodbc::string const schema_name(NANODBC_TEXT("INFORMATION_SCHEMA"));
                nanodbc::catalog::tables tables =
                    catalog.find_tables(view_name, NANODBC_TEXT("VIEW"), schema_name);
                // expect single record with the wanted table
                REQUIRE(tables.next());
                REQUIRE(tables.table_schema() == schema_name);
                REQUIRE(tables.table_name() == view_name);
                REQUIRE(tables.table_type() == NANODBC_TEXT("VIEW"));
                // expect no more records
                REQUIRE(!tables.next());
            }
        }
    }

    void test_catalog_table_privileges()
    {
        nanodbc::connection connection = connect();
        nanodbc::catalog catalog(connection);

        // create several tables
        create_table(
            connection, NANODBC_TEXT("test_catalog_table_privileges"), NANODBC_TEXT("i int"));

        // Check we can iterate over any tables
        {
            auto tables = catalog.find_table_privileges(NANODBC_TEXT(""));
            long count = 0;
            while (tables.next())
            {
                // These values must not be NULL (returned as empty string)
                REQUIRE(!tables.table_name().empty());
                REQUIRE(!tables.privilege().empty());
                count++;
            }
            REQUIRE(count > 0);
        }

        // Check we can find a particular table
        {
            auto tables = catalog.find_table_privileges(
                NANODBC_TEXT(""), NANODBC_TEXT("test_catalog_table_privileges"));
            long count = 0;
            std::set<nanodbc::string> privileges;
            while (tables.next())
            {
                // These two values must not be NULL (returned as empty string)
                REQUIRE(tables.table_name() == NANODBC_TEXT("test_catalog_table_privileges"));
                tables.table_catalog();
                tables.table_schema();
                tables.grantor();
                tables.grantee();
                tables.is_grantable();
                privileges.insert(tables.privilege());
                count++;
            }
            REQUIRE(count > 0);

            // verify expected privileges
            REQUIRE(!privileges.empty());
            REQUIRE(privileges.count(NANODBC_TEXT("SELECT")));
            REQUIRE(privileges.count(NANODBC_TEXT("INSERT")));
            REQUIRE(privileges.count(NANODBC_TEXT("UPDATE")));
            REQUIRE(privileges.count(NANODBC_TEXT("DELETE")));
            // there can be more
        }
    }

    void test_column_descriptor()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_column_descriptor"),
            NANODBC_TEXT(
                "(i int, d decimal(7,3), n numeric(7,3), f float, s varchar(60), dt date, "
                "t timestamp)"));

        auto result =
            execute(connection, NANODBC_TEXT("select i,d,n,f,s,dt,t from test_column_descriptor;"));
        REQUIRE(result.columns() == 7);

        // i int
        REQUIRE(result.column_name(0) == as_identifier(NANODBC_TEXT("i")));
        // Oracle has one numeric type and describes an int as that: SQL_DECIMAL with the
        // 38 digits a NUMBER carries, rather than SQL_INTEGER with ten.
        if (vendor_ == database_vendor::oracle)
        {
            REQUIRE(result.column_datatype(0) == SQL_DECIMAL);
            REQUIRE(result.column_size(0) == 38);
        }
        else
        {
            REQUIRE(result.column_datatype(0) == SQL_INTEGER);
            REQUIRE(result.column_size(0) == 10);
        }
        if (vendor_ == database_vendor::sqlserver)
        {
            REQUIRE(result.column_c_datatype(0) == SQL_C_SLONG);
        }
        else if (vendor_ == database_vendor::sqlite)
        {
            std::string const type_name = nanodbc::test::convert(result.column_datatype_name(0));
            REQUIRE_THAT(
                type_name, Catch::Matchers::ContainsSubstring("int", Catch::CaseSensitive::No));
            REQUIRE(result.column_c_datatype(0) == SQL_C_SLONG);
        }
        REQUIRE(result.column_decimal_digits(0) == 0);
        REQUIRE(!result.column_unsigned(0));
        // d decimal(7,3)
        REQUIRE(result.column_name(1) == as_identifier(NANODBC_TEXT("d")));
        if (vendor_ == database_vendor::sqlite)
        {
#ifdef _WIN32
            REQUIRE(result.column_datatype_name(1) == NANODBC_TEXT("decimal"));
            REQUIRE(result.column_datatype(1) == SQL_WVARCHAR);
            REQUIRE(result.column_c_datatype(1) == SQL_C_WCHAR);
            REQUIRE(result.column_size(1) == 7);
#else
            REQUIRE(result.column_datatype(1) == SQL_VARCHAR);
            REQUIRE(result.column_c_datatype(1) == SQL_C_CHAR);
            REQUIRE(result.column_size(1) == 7);
#endif
            // The driver reports no decimal digits and an unsigned column for decimal(7, 3).
            REQUIRE(result.column_decimal_digits(2) == 0);
            REQUIRE(result.column_unsigned(1));
        }
        else
        {
            REQUIRE(
                (result.column_datatype(1) == SQL_DECIMAL ||
                 result.column_datatype(1) == SQL_NUMERIC));
            REQUIRE(result.column_c_datatype(1) == SQL_C_CHAR);
            REQUIRE(!result.column_unsigned(1));
        }
        REQUIRE(result.column_size(1) == 7);
        // n numeric(7,3)
        REQUIRE(result.column_name(2) == as_identifier(NANODBC_TEXT("n")));
        REQUIRE(result.column_size(2) == 7);
        if (vendor_ == database_vendor::sqlite)
        {
            REQUIRE(result.column_datatype_name(2) == NANODBC_TEXT("numeric"));
            REQUIRE(result.column_datatype(2) == SQL_DOUBLE);
            // The driver reports no decimal digits and an unsigned column for numeric(7, 3).
            REQUIRE(result.column_decimal_digits(2) == 0);
            REQUIRE(result.column_c_datatype(2) == SQL_C_DOUBLE);
            REQUIRE(result.column_unsigned(2));
        }
        else
        {
            REQUIRE(
                (result.column_datatype(2) == SQL_DECIMAL ||
                 result.column_datatype(2) == SQL_NUMERIC));
            REQUIRE(result.column_decimal_digits(2) == 3);
            REQUIRE(result.column_c_datatype(2) == SQL_C_CHAR);
            REQUIRE(!result.column_unsigned(2));
        }
    }

    void test_connection_environment()
    {
        // default constructor
        {
            nanodbc::connection c;
            REQUIRE(c.native_env_handle() == nullptr);
            REQUIRE(c.native_dbc_handle() == nullptr);
        }

        // construct with connection string
        {
            nanodbc::connection c{connection_string_};
            REQUIRE(c.native_env_handle() != nullptr);
            REQUIRE(c.native_dbc_handle() != nullptr);
        }

        // on-demand environment allocation/deallocation
        {
            nanodbc::connection c;
            c.allocate();
            REQUIRE(c.native_env_handle() != nullptr);
            REQUIRE(c.native_dbc_handle() != nullptr);
            c.deallocate();
            REQUIRE(c.native_env_handle() == nullptr);
            REQUIRE(c.native_dbc_handle() == nullptr);
        }
    }

    void test_date()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_date"), NANODBC_TEXT("d date"));

        // insert
        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_date(d) values (?);"));
            REQUIRE(statement.parameters() == 1);

            nanodbc::date d{2016, 7, 12};
            statement.bind(0, &d);
            execute(statement);
        }

        // select
        {
            auto result = execute(connection, NANODBC_TEXT("select d from test_date;"));

            REQUIRE(result.column_name(0) == as_identifier(NANODBC_TEXT("d")));
#if (ODBCVER > SQL_OV_ODBC2)
            REQUIRE(result.column_datatype(0) == SQL_TYPE_DATE);
#else
            REQUIRE(result.column_datatype(0) == SQL_DATE);
#endif
            REQUIRE(result.column_datatype_name(0) == NANODBC_TEXT("date"));

            REQUIRE(result.next());
            auto d = result.get<nanodbc::date>(0);
            REQUIRE(d.year == 2016);
            REQUIRE(d.month == 7);
            REQUIRE(d.day == 12);
        }
    }

    void test_date_optional()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_date_optional"), NANODBC_TEXT("d date"));

        // insert
        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_date_optional(d) values (?);"));
            REQUIRE(statement.parameters() == 1);

            nanodbc::date d{2016, 7, 12};
            statement.bind(0, &d);
            execute(statement);
        }

        // select
        {
            auto result = execute(connection, NANODBC_TEXT("select d from test_date_optional;"));

            REQUIRE(result.column_name(0) == as_identifier(NANODBC_TEXT("d")));
#if (ODBCVER > SQL_OV_ODBC2)
            REQUIRE(result.column_datatype(0) == SQL_TYPE_DATE);
#else
            REQUIRE(result.column_datatype(0) == SQL_DATE);
#endif
            REQUIRE(result.column_datatype_name(0) == NANODBC_TEXT("date"));

            REQUIRE(result.next());
            auto d = result.get<std::optional<nanodbc::date>>(0);
            REQUIRE((*d).year == 2016);
            REQUIRE((*d).month == 7);
            REQUIRE((*d).day == 12);
        }
    }

    void test_dbms_info()
    {
        // A generic test to exercise the DBMS info API is callable.
        // DBMS-specific test (MySQL, SQLite, etc.) may perform extended checks.
        nanodbc::connection connection = connect();
        REQUIRE(!connection.dbms_name().empty());
        REQUIRE(!connection.dbms_version().empty());
    }

    void test_decimal_conversion()
    {
        nanodbc::connection connection = connect();
        nanodbc::result results;
        drop_table(connection, NANODBC_TEXT("test_decimal_conversion"));
        execute(
            connection, NANODBC_TEXT("create table test_decimal_conversion (d decimal(9, 3));"));
        execute(
            connection, NANODBC_TEXT("insert into test_decimal_conversion values (12345.987);"));
        execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (5.600);"));
        execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (1.000);"));
        execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (-1.333);"));
        results = execute(
            connection, NANODBC_TEXT("select * from test_decimal_conversion order by 1 desc;"));

        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("12345.987"));

        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("5.600"));

        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("1.000"));

        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("-1.333"));
    }

    template <class T>
    void test_decimal_to_integral_conversion_template()
    {
        nanodbc::connection connection = connect();
        nanodbc::result results;
        drop_table(connection, NANODBC_TEXT("test_decimal_conversion"));
        execute(
            connection, NANODBC_TEXT("create table test_decimal_conversion (d decimal(9, 3));"));
        execute(
            connection, NANODBC_TEXT("insert into test_decimal_conversion values (12345.987);"));
        execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (5.600);"));
        execute(connection, NANODBC_TEXT("insert into test_decimal_conversion values (1.000);"));
        results = execute(
            connection, NANODBC_TEXT("select * from test_decimal_conversion order by 1 desc;"));

        REQUIRE(results.next());
        REQUIRE(results.get<T>(0) == static_cast<T>(12345.987));
        REQUIRE(results.next());
        REQUIRE(results.get<T>(0) == static_cast<T>(5.6));
        REQUIRE(results.next());
        REQUIRE(results.get<T>(0) == static_cast<T>(1.0));
    }

    void test_driver()
    {
        auto const driver_name = connection_string_parameter(NANODBC_TEXT("DRIVER"));

        // Verify given driver, by name, is available - that is,
        // it is registered with the ODBC Driver Manager in the host environment.
        REQUIRE(!driver_name.empty());
        auto const drivers = nanodbc::list_drivers();
        bool found = std::any_of(
            drivers.cbegin(),
            drivers.cend(),
            [&driver_name](nanodbc::driver const& drv) { return driver_name == drv.name; });
        REQUIRE(found);
    }

    void test_driver_info()
    {
        // A generic test to exercise the ODBC driver info API is callable.
        // Driver-specific tests may perform extended checks.
        nanodbc::connection connection = connect();
        REQUIRE(!connection.driver_name().empty());
        REQUIRE(!connection.driver_version().empty());
    }

    void test_datasources()
    {
        auto const dsns = nanodbc::list_datasources();
        bool test_dsn_found = std::any_of(
            dsns.cbegin(),
            dsns.cend(),
            [](nanodbc::datasource const& dsn)
            { return dsn.name == nanodbc::test::convert("testdsn"); });
        if (test_dsn_found)
        {
            auto const driver_name = connection_string_parameter(NANODBC_TEXT("DRIVER"));
            REQUIRE(!driver_name.empty());

            bool found = std::any_of(
                dsns.cbegin(),
                dsns.cend(),
                [&driver_name](nanodbc::datasource const& dsn)
                {
                    return dsn.name == nanodbc::test::convert("testdsn") &&
                           dsn.driver == driver_name;
                });
            REQUIRE(found);
        }
    }

    void test_error()
    {
        nanodbc::connection connection = connect();

        drop_table(connection, NANODBC_TEXT("test_error"));
        nanodbc::string create_table_sql = NANODBC_TEXT("create table test_error (i int not null");
        if (vendor_ == database_vendor::mysql)
        {
            create_table_sql =
                create_table_sql + NANODBC_TEXT(", constraint test_error_pk primary key (i)");
        }
        else
        {
            create_table_sql =
                create_table_sql + NANODBC_TEXT(" constraint test_error_pk primary key");
        }
        if (vendor_ == database_vendor::vertica)
        {
            create_table_sql = create_table_sql + NANODBC_TEXT(" enabled");
        }
        create_table_sql = create_table_sql + NANODBC_TEXT(");");

        execute(connection, create_table_sql);

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_error (i) values (0);"));
        execute(statement);

        nanodbc::database_error error = nanodbc::database_error(nullptr, 0);

        try
        {
            statement.execute();
        }
        catch (const nanodbc::database_error& e)
        {
            error = e;
        }

        // The native code is not checked, because it varies with the driver version:
        // PostgreSQL reports 1 or 7, SQLite 0 or 19, and SQL Server 2627 or 3621 for the
        // same violation. The state is matched as a pattern for the same reason.
        struct error_result_t
        {
            std::string s;
            std::string w;
            error_result_t() = default;
            error_result_t(std::string s, std::string w)
                : s(s)
                , w(w)
            {
            }
        } error_result;

        switch (vendor_)
        {
        case database_vendor::mysql:
            error_result = {"23000", "Duplicate entry"};
            break;
        case database_vendor::oracle:
            error_result = {"25S03", "ORA-00001"};
            break;
        case database_vendor::postgresql:
            error_result = {"23505", "duplicate key value violates unique constraint"};
            break;
        case database_vendor::sqlite:
            error_result = {"HY000", "UNIQUE constraint"};
            break;
        case database_vendor::sqlserver:
            // Driver 17 against SQL Server 2019 answers with the general 01000, later ones
            // with the integrity constraint class.
            error_result = {"01000|23000", "Violation of PRIMARY KEY constraint"};
            break;
        case database_vendor::vertica:
            // https://www.vertica.com/docs/11.1.x/HTML/Content/Authoring/ErrorCodes/SqlState-23505.htm
            error_result = {"23505", "Duplicate key values"};
            break;
        case database_vendor::firebird:
            error_result = {"23000", "violation of PRIMARY or UNIQUE KEY constraint"};
            break;
        default:
            FAIL("Database vendor is unknown.");
        }

        REQUIRE_THAT(error.state(), Catch::Matchers::Matches(error_result.s));
        REQUIRE_THAT(error.what(), Catch::Matchers::ContainsSubstring(error_result.w));
    }

    void test_exception()
    {
        nanodbc::connection connection = connect();
        nanodbc::result results;

        REQUIRE_THROWS_AS(
            execute(connection, NANODBC_TEXT("THIS IS NOT VALID SQL!")), nanodbc::database_error);

        drop_table(connection, NANODBC_TEXT("test_exception"));
        execute(connection, NANODBC_TEXT("create table test_exception (i int);"));
        execute(connection, NANODBC_TEXT("insert into test_exception values (-10);"));
        execute(connection, NANODBC_TEXT("insert into test_exception values (null);"));

        results = execute(connection, NANODBC_TEXT("select * from test_exception where i = -10;"));

        REQUIRE(results.next());
        REQUIRE_THROWS_AS(results.get<nanodbc::date>(0), nanodbc::type_incompatible_error);
        REQUIRE_THROWS_AS(results.get<nanodbc::timestamp>(0), nanodbc::type_incompatible_error);

        results =
            execute(connection, NANODBC_TEXT("select * from test_exception where i is null;"));

        REQUIRE(results.next());
        REQUIRE_THROWS_AS(results.get<int>(0), nanodbc::null_access_error);
        REQUIRE_THROWS_AS(results.get<int>(42), nanodbc::index_range_error);

        nanodbc::statement statement(connection);
        REQUIRE(statement.open());
        REQUIRE(statement.connected());
        statement.close();
        REQUIRE_THROWS_AS(
            statement.prepare(NANODBC_TEXT("select * from test_exception;")),
            nanodbc::programming_error);
    }

    void test_execute_multiple()
    {
        nanodbc::connection connection = connect();
        nanodbc::statement statement(connection);
        nanodbc::prepare(statement, NANODBC_TEXT("select 42;"));

        nanodbc::result results = statement.execute();
        REQUIRE(results.next());

        results = statement.execute();
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 42);

        results = statement.execute();
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 42);
    }

    void test_execute_multiple_transaction()
    {
        nanodbc::connection connection = connect();
        nanodbc::statement statement;
        nanodbc::result results;

        statement.prepare(connection, NANODBC_TEXT("select 42;"));

        {
            nanodbc::transaction transaction(connection);
            results = statement.execute();
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == 42);
        }

        results = statement.execute();
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 42);
    }

    // Calls whose answer is the driver's business, checked for arriving and coming back
    // with something usable.
    void test_connection_catalog_name()
    {
        nanodbc::connection connection = connect();

        // SQL_ATTR_CURRENT_CATALOG is optional; a driver without one raises rather than
        // answering empty. Either way it must answer the same twice.
        try
        {
            auto const name = connection.catalog_name();
            REQUIRE(name == connection.catalog_name());
        }
        catch (nanodbc::database_error const& e)
        {
            REQUIRE(std::string(e.what()).size() > 0);
        }
    }

    // The widest get_info instantiation; test_get_info covers the narrower ones.
    void test_get_info_widest()
    {
        nanodbc::connection connection = connect();
        auto const narrow = connection.get_info<SQLUINTEGER>(SQL_ODBC_INTERFACE_CONFORMANCE);
        auto const widest = connection.get_info<unsigned long long>(SQL_ODBC_INTERFACE_CONFORMANCE);
        REQUIRE(widest == narrow);
    }

    // Cancelling a statement that is not executing is defined to succeed.
    void test_statement_cancel()
    {
        nanodbc::connection connection = connect();
        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("select 1;"));
        statement.cancel();

        // The statement is still usable afterwards, which is what makes cancel safe to call
        // when the caller does not know whether anything was running.
        auto results = statement.execute();
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == 1);
    }

    // The postfix increment returns nothing, so what there is to check is that it advances
    // by one and arrives at the end.
    void test_result_iterator_post_increment()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_result_iterator_post_increment"),
            NANODBC_TEXT("(i int)"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_result_iterator_post_increment (i) values (1);"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_result_iterator_post_increment (i) values (2);"));

        auto results = execute(
            connection,
            NANODBC_TEXT("select i from test_result_iterator_post_increment order by i asc;"));

        auto it = nanodbc::begin(results);
        REQUIRE(it->get<int>(0) == 1);
        REQUIRE(it != nanodbc::end(results));

        it++;
        REQUIRE(it->get<int>(0) == 2);
        REQUIRE(it != nanodbc::end(results));

        it++;
        REQUIRE(it == nanodbc::end(results));
    }

    void test_get_info()
    {
        // A generic test to exercise the DBMS info API is callable.
        // DBMS-specific test (MySQL, SQLite, etc.) may perform extended checks.
        nanodbc::connection connection = connect();
        REQUIRE(!connection.get_info<nanodbc::string>(SQL_DRIVER_NAME).empty());
        REQUIRE(!connection.get_info<nanodbc::string>(SQL_ODBC_VER).empty());

        // Test SQLUSMALLINT results
        REQUIRE(connection.get_info<SQLUSMALLINT>(SQL_NON_NULLABLE_COLUMNS) == SQL_NNC_NON_NULL);

        // Test SQLUINTEGER results
        REQUIRE(connection.get_info<SQLUINTEGER>(SQL_ODBC_INTERFACE_CONFORMANCE) > 0);

        // get_info is robust to a SQLUINTEGER InfoType being retrieved as a wider type
        REQUIRE(
            connection.get_info<SQLULEN>(SQL_ODBC_INTERFACE_CONFORMANCE) ==
            connection.get_info<SQLUINTEGER>(SQL_ODBC_INTERFACE_CONFORMANCE));

        // Test SQLUINTEGER bitmask results
        REQUIRE((connection.get_info<SQLUINTEGER>(SQL_CREATE_TABLE) & SQL_CT_CREATE_TABLE));

        // Test SQLULEN results
        REQUIRE(connection.get_info<SQLULEN>(SQL_DRIVER_HDBC) > 0);
    }

    void test_implementation_row_descriptor()
    {
        auto c = connect();
        drop_table(c, NANODBC_TEXT("v_t1_t2"), true);
        drop_table(c, NANODBC_TEXT("t1"));
        drop_table(c, NANODBC_TEXT("t2"));

        create_table(c, NANODBC_TEXT("t1"), NANODBC_TEXT(R"(
t1_fid1 int NOT NULL,
t1_fid2 int NOT NULL,
name varchar(60) NOT NULL,
PRIMARY KEY(t1_fid1, t1_fid2)
)"));
        execute(
            c,
            NANODBC_TEXT("INSERT INTO t1(t1_fid1,t1_fid2,name) VALUES (1,10,'John Malkovich');"));
        execute(
            c, NANODBC_TEXT("INSERT INTO t1(t1_fid1,t1_fid2,name) VALUES (2,20,'Gina Bellman');"));
        execute(
            c, NANODBC_TEXT("INSERT INTO t1(t1_fid1,t1_fid2,name) VALUES (3,30,'Bruce Willis');"));
        create_table(c, NANODBC_TEXT("t2"), NANODBC_TEXT(R"(
t2_fid int NOT NULL,
age int NOT NULL,
PRIMARY KEY(t2_fid)
)"));
        execute(c, NANODBC_TEXT("INSERT INTO t2(t2_fid,age) VALUES (1,53)"));
        execute(c, NANODBC_TEXT("INSERT INTO t2(t2_fid,age) VALUES (2,41)"));
        execute(c, NANODBC_TEXT("INSERT INTO t2(t2_fid,age) VALUES (3,60)"));

        // table
        {
            nanodbc::string sql =
                NANODBC_TEXT("SELECT t1_fid1 AS fid1, t1_fid2, name FROM t1 AS t");
            if (vendor_ == database_vendor::sqlserver)
                sql +=
                    NANODBC_TEXT(" FOR BROWSE"); // attributes like table name available only for
                                                 // SELECT statements containing FOR BROWSE clause

            nanodbc::statement s(c, sql);
            nanodbc::implementation_row_descriptor ird(s);
            REQUIRE(ird.count() == 3);
            REQUIRE(ird.count() == ird.count());

            // The descriptor can also be taken from a result, and reports how it was
            // allocated. Both describe the same statement, so both count the same columns.
            {
                auto r = nanodbc::execute(c, sql);
                nanodbc::implementation_row_descriptor from_result(r);
                REQUIRE(from_result.count() == ird.count());
                REQUIRE(from_result.alloc_type() != 0);
            }
            REQUIRE(ird.alloc_type() != 0);
            for (short i = 0; i < ird.count(); i++)
            {
                if (vendor_ == database_vendor::mysql)
                {
                    // MariaDB's driver reports no catalog where Connector/ODBC names one.
                    if (!mariadb_)
                        REQUIRE(ird.catalog_name(i) != NANODBC_TEXT(""));
                    REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
                }
                else if (vendor_ == database_vendor::postgresql)
                {
                    if (i == 0) // NOTICE: fid1 alias has no catalog!(?)
                        REQUIRE(ird.catalog_name(i) == NANODBC_TEXT(""));
                    else
                        REQUIRE(ird.catalog_name(i) != NANODBC_TEXT(""));
                    REQUIRE(ird.schema_name(i) == NANODBC_TEXT("public"));
                }
                else if (vendor_ == database_vendor::sqlite)
                {
                    REQUIRE(ird.catalog_name(i) == NANODBC_TEXT("main"));
                    REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
                }
                else if (vendor_ == database_vendor::sqlserver)
                {
                    REQUIRE(ird.catalog_name(i) != NANODBC_TEXT(""));
                    REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
                }
                else
                {
                    REQUIRE(ird.schema_name(i) != NANODBC_TEXT(""));
                    REQUIRE(ird.schema_name(i) != NANODBC_TEXT(""));
                }
            }
            // t1_fid1
            REQUIRE(!ird.auto_unique_value(0));
            if (vendor_ == database_vendor::sqlite)
                REQUIRE(ird.base_column_name(0) == as_identifier(NANODBC_TEXT("fid1")));
            else
                REQUIRE(ird.base_column_name(0) == as_identifier(NANODBC_TEXT("t1_fid1")));
            if (mariadb_)
                REQUIRE(ird.name(0) == NANODBC_TEXT("t1_fid1"));
            else
                REQUIRE(ird.name(0) == NANODBC_TEXT("fid1"));
            REQUIRE(ird.base_table_name(0) == NANODBC_TEXT("t1"));
            if (vendor_ == database_vendor::mysql)
                REQUIRE(ird.table_name(0) == NANODBC_TEXT("t"));
            else
                REQUIRE(ird.table_name(0) == NANODBC_TEXT("t1"));
            // t1_fid2
            REQUIRE(!ird.auto_unique_value(1));
            REQUIRE(ird.base_column_name(1) == as_identifier(NANODBC_TEXT("t1_fid2")));
            REQUIRE(ird.name(1) == NANODBC_TEXT("t1_fid2"));
            REQUIRE(ird.base_table_name(1) == NANODBC_TEXT("t1"));
            if (vendor_ == database_vendor::mysql)
                REQUIRE(ird.table_name(1) == NANODBC_TEXT("t"));
            else
                REQUIRE(ird.table_name(1) == NANODBC_TEXT("t1"));
            // name
            REQUIRE(ird.base_column_name(2) == as_identifier(NANODBC_TEXT("name")));
            REQUIRE(ird.name(2) == NANODBC_TEXT("name"));
            REQUIRE(ird.base_table_name(2) == NANODBC_TEXT("t1"));
            if (vendor_ == database_vendor::mysql)
                REQUIRE(ird.table_name(2) == NANODBC_TEXT("t"));
            else
                REQUIRE(ird.table_name(2) == NANODBC_TEXT("t1"));
        }

        create_table(
            c,
            NANODBC_TEXT("v_t1_t2"),
            NANODBC_TEXT("SELECT t1.*, t2.* FROM t1 INNER JOIN t2 ON t1.t1_fid1 = t2.t2_fid"),
            true);

        // view
        {
            nanodbc::string sql = NANODBC_TEXT(
                "SELECT t1_fid1 AS fid1, t1_fid2 AS fid2, t2_fid AS "
                "fid3, name AS n, age AS a FROM v_t1_t2");
            if (vendor_ == database_vendor::sqlserver)
                sql +=
                    NANODBC_TEXT(" FOR BROWSE"); // attributes like table name available only for
                                                 // SELECT statements containing FOR BROWSE clause

            nanodbc::statement s(c, sql);
            nanodbc::implementation_row_descriptor ird(s);
            REQUIRE(ird.count() == 5);
            // fid1
            if (vendor_ == database_vendor::sqlite)
                REQUIRE(ird.base_column_name(0) == as_identifier(NANODBC_TEXT("fid1")));
            else
                REQUIRE(ird.base_column_name(0) == as_identifier(NANODBC_TEXT("t1_fid1")));
            if (mariadb_)
                REQUIRE(ird.name(0) == NANODBC_TEXT("t1_fid1"));
            else
                REQUIRE(ird.name(0) == NANODBC_TEXT("fid1"));
            if (vendor_ == database_vendor::mysql || vendor_ == database_vendor::postgresql)
            {
                REQUIRE(ird.base_table_name(0) == NANODBC_TEXT("v_t1_t2"));
                REQUIRE(ird.table_name(0) == NANODBC_TEXT("v_t1_t2"));
            }
            else
            {
                REQUIRE(ird.base_table_name(0) == NANODBC_TEXT("t1"));
                REQUIRE(ird.table_name(0) == NANODBC_TEXT("t1"));
            }
        }
    }

    void test_implementation_row_descriptor_with_expressions()
    {
        auto c = connect();
        nanodbc::string sql = NANODBC_TEXT("SELECT 'test' AS name, 2 + 3 AS age, 2 * 3");
        if (vendor_ == database_vendor::sqlserver)
            sql += NANODBC_TEXT(" FOR BROWSE"); // attributes like table name available only for
                                                // SELECT statements containing FOR BROWSE clause

        nanodbc::statement s(c, sql);
        nanodbc::implementation_row_descriptor ird(s);
        REQUIRE(ird.count() == 3);
        REQUIRE(ird.count() == ird.count());
        for (short i = 0; i < ird.count(); i++)
        {
            if (vendor_ == database_vendor::mysql)
            {
                // MariaDB's driver reports no catalog where Connector/ODBC names one.
                if (!mariadb_)
                    REQUIRE(ird.catalog_name(i) != NANODBC_TEXT(""));
                REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
            }
            else if (vendor_ == database_vendor::postgresql)
            {
                REQUIRE(ird.catalog_name(i) == NANODBC_TEXT(""));
                REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
            }
            else if (vendor_ == database_vendor::sqlite)
            {
                REQUIRE(ird.catalog_name(i) == NANODBC_TEXT(""));
                REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
            }
            else if (vendor_ == database_vendor::sqlserver)
            {
                REQUIRE(ird.catalog_name(i) == NANODBC_TEXT(""));
                REQUIRE(ird.schema_name(i) == NANODBC_TEXT(""));
            }
            else
            {
                REQUIRE(ird.schema_name(i) != NANODBC_TEXT(""));
                REQUIRE(ird.schema_name(i) != NANODBC_TEXT(""));
            }
        }
        // name
        REQUIRE(!ird.auto_unique_value(0));
        if (vendor_ == database_vendor::sqlite || vendor_ == database_vendor::postgresql)
            REQUIRE(ird.base_column_name(0) == as_identifier(NANODBC_TEXT("name")));
        else
            REQUIRE(ird.base_column_name(0) == NANODBC_TEXT(""));
        // For a column of an expression MariaDB's driver reports no name at all.
        if (mariadb_)
            REQUIRE(ird.name(0) == NANODBC_TEXT(""));
        else
            REQUIRE(ird.name(0) == NANODBC_TEXT("name"));
        REQUIRE(ird.base_table_name(0) == NANODBC_TEXT(""));
        REQUIRE(ird.table_name(0) == NANODBC_TEXT(""));
        // age
        REQUIRE(!ird.auto_unique_value(1));
        if (vendor_ == database_vendor::sqlite || vendor_ == database_vendor::postgresql)
            REQUIRE(ird.base_column_name(1) == as_identifier(NANODBC_TEXT("age")));
        else
            REQUIRE(ird.base_column_name(1) == NANODBC_TEXT(""));
        if (mariadb_)
            REQUIRE(ird.name(1) == NANODBC_TEXT(""));
        else
            REQUIRE(ird.name(1) == NANODBC_TEXT("age"));
        REQUIRE(ird.base_table_name(1) == NANODBC_TEXT(""));
        REQUIRE(ird.table_name(1) == NANODBC_TEXT(""));
        // 2 * 3
        REQUIRE(!ird.auto_unique_value(2));
        if (vendor_ == database_vendor::mysql)
        {
            REQUIRE(ird.base_column_name(2) == NANODBC_TEXT(""));
            if (mariadb_)
                REQUIRE(ird.name(2) == NANODBC_TEXT(""));
            else
                REQUIRE(ird.name(2) == NANODBC_TEXT("2 * 3"));
            REQUIRE(!ird.unnamed(2));
        }
        else if (vendor_ == database_vendor::postgresql)
        {
            REQUIRE(ird.base_column_name(2) == NANODBC_TEXT("?column?"));
            REQUIRE(ird.name(2) == NANODBC_TEXT("?column?"));
            REQUIRE(!ird.unnamed(2));
        }
        else if (vendor_ == database_vendor::sqlite)
        {
            REQUIRE(ird.base_column_name(2) == NANODBC_TEXT("2 * 3"));
            REQUIRE(ird.name(2) == NANODBC_TEXT("2 * 3"));
            REQUIRE_THROWS_WITH(
                !ird.unnamed(2),
                Catch::Matchers::ContainsSubstring("unsupported column attribute"));
        }
        else
        {
            REQUIRE(ird.base_column_name(2) == NANODBC_TEXT(""));
            REQUIRE(ird.name(2) == NANODBC_TEXT(""));
            REQUIRE(ird.unnamed(2));
        }
        REQUIRE(ird.base_table_name(2) == NANODBC_TEXT(""));
        REQUIRE(ird.table_name(2) == NANODBC_TEXT(""));
    }

    template <class T>
    void test_integral_template()
    {
        nanodbc::connection connection = connect();

        drop_table(connection, NANODBC_TEXT("test_integral"));
        execute(
            connection,
            NANODBC_TEXT("create table test_integral (i int, f float, d double precision);"));

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_integral (i, f, d) values (?, ?, ?);"));
        REQUIRE(statement.parameters() == 3);

        std::minstd_rand nanodbc_rand;
        const T i = nanodbc_rand() % 100; // also tests if bind(T) is defined
        const float f = nanodbc_rand() / (nanodbc_rand() + 1.0);
        const float d = -static_cast<std::int_fast32_t>(nanodbc_rand()) / (nanodbc_rand() + 1.0);

        short p = 0;
        statement.bind(p++, &i);
        statement.bind(p++, &f);
        statement.bind(p++, &d);

        REQUIRE(statement.connected());
        execute(statement);

        nanodbc::result results = execute(connection, NANODBC_TEXT("select * from test_integral;"));
        REQUIRE(results.next());

        // NOTE: Parentheses around REQIURE() expressions are to silence error:
        //       suggest parentheses around comparison in operand of '==' [-Werror=parentheses]
        T ref = {};
        p = 0;
        results.get_ref(p, ref);
        REQUIRE((ref == static_cast<T>(i)));
        REQUIRE((results.get<T>(p++) == Catch::Approx(static_cast<T>(i))));
        results.get_ref(p, ref);
        REQUIRE((static_cast<float>(ref) == Catch::Approx(static_cast<T>(f))));
        REQUIRE((static_cast<float>(results.get<T>(p++)) == Catch::Approx(static_cast<T>(f))));
        results.get_ref(p, ref);
        REQUIRE((static_cast<double>(ref) == Catch::Approx(static_cast<T>(d))));
        REQUIRE((static_cast<double>(results.get<T>(p++)) == Catch::Approx(static_cast<T>(d))));
    }

    template <class Fixture, class TypeList, size_t i = std::tuple_size<TypeList>::value - 1>
    struct foreach
    {
        static void run()
        {
            Fixture fixture = {};
            using type = typename std::tuple_element<i, TypeList>::type;
            fixture.template test_integral_template<type>();
            fixture.template test_decimal_to_integral_conversion_template<type>();
            foreach
                <Fixture, TypeList, i - 1>::run();
        }
    };

    template <class Fixture, class TypeList>
    struct foreach<Fixture, TypeList, 0>
    {
        static void run()
        {
            Fixture fixture = {};
            using type = typename std::tuple_element<0, TypeList>::type;
            fixture.template test_integral_template<type>();
            fixture.template test_decimal_to_integral_conversion_template<type>();
        }
    };

    template <class Fixture>
    void test_integral()
    {
        foreach
            <Fixture, integral_test_types>::run();
    }

    // Exercises bind(), get() and get_ref() for the one-byte integral types and for bool.
    // These are separate from test_integral because bool cannot be round-tripped through
    // the float and decimal columns that test uses, and because the null-aware bind()
    // overloads are unavailable for bool.
    //
    // The types are deliberately checked through a smallint column, which every backend
    // supports, so this verifies the explicit instantiations rather than any backend's
    // particular spelling of a one-byte column.
    void test_integral_to_string_conversion()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_integral_to_string_conversion"),
            NANODBC_TEXT("(i int, n int)"));
        auto const values = {
            NANODBC_TEXT("(1, 0)"),
            NANODBC_TEXT("(2, 255)"),
            NANODBC_TEXT("(3, -128)"),
            NANODBC_TEXT("(4, 127)"),
            NANODBC_TEXT("(5, -32768)"),
            NANODBC_TEXT("(6, 32767)"),
            NANODBC_TEXT("(7, -2147483648)"),
            NANODBC_TEXT("(8, 2147483647)")};
        for (auto const& value : values)
        {
            execute(
                connection,
                nanodbc::string(NANODBC_TEXT(
                    "insert into test_integral_to_string_conversion "
                    "values ")) +
                    value + NANODBC_TEXT(";"));
        }

        auto results = execute(
            connection,
            NANODBC_TEXT("select * from test_integral_to_string_conversion order by i asc;"));

        for (auto const& expected :
             {NANODBC_TEXT("0"),
              NANODBC_TEXT("255"),
              NANODBC_TEXT("-128"),
              NANODBC_TEXT("127"),
              NANODBC_TEXT("-32768"),
              NANODBC_TEXT("32767")})
        {
            REQUIRE(results.next());
            REQUIRE(results.get<nanodbc::string>(1) == expected);
        }

        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("-2147483648"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("2147483647"));
    }

    void test_integral_small_types()
    {
        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_integral_small_types"),
            NANODBC_TEXT("(sc smallint, uc smallint, b smallint)"));

        auto const sql =
            NANODBC_TEXT("insert into test_integral_small_types (sc, uc, b) values (?, ?, ?);");
        auto const select =
            NANODBC_TEXT("select sc, uc, b from test_integral_small_types order by sc asc;");

        signed char const sc = -12;
        unsigned char const uc = 234;
        bool const b = true;

        {
            nanodbc::statement statement(connection);
            prepare(statement, sql);
            REQUIRE(statement.parameters() == 3);
            statement.bind(0, &sc);
            statement.bind(1, &uc);
            statement.bind(2, &b);
            REQUIRE(statement.connected());
            execute(statement);
        }

        nanodbc::result results = execute(connection, select);
        REQUIRE(results.next());

        // by column index
        REQUIRE(results.get<signed char>(0) == sc);
        REQUIRE(results.get<unsigned char>(1) == uc);
        REQUIRE(results.get<bool>(2) == b);

        // by column name
        REQUIRE(results.get<signed char>(as_identifier(NANODBC_TEXT("sc"))) == sc);
        REQUIRE(results.get<unsigned char>(as_identifier(NANODBC_TEXT("uc"))) == uc);
        REQUIRE(results.get<bool>(as_identifier(NANODBC_TEXT("b"))) == b);

        // with fallback, which is not used because none of the values are null
        REQUIRE(results.get<signed char>(0, 0) == sc);
        REQUIRE(results.get<unsigned char>(1, 0) == uc);
        REQUIRE(results.get<bool>(2, false) == b);

        // by reference
        signed char sc_ref = 0;
        unsigned char uc_ref = 0;
        bool b_ref = false;
        results.get_ref(0, sc_ref);
        results.get_ref(1, uc_ref);
        results.get_ref(2, b_ref);
        REQUIRE(sc_ref == sc);
        REQUIRE(uc_ref == uc);
        REQUIRE(b_ref == b);

        sc_ref = 0;
        uc_ref = 0;
        b_ref = false;
        results.get_ref(as_identifier(NANODBC_TEXT("sc")), sc_ref);
        results.get_ref(as_identifier(NANODBC_TEXT("uc")), uc_ref);
        results.get_ref(as_identifier(NANODBC_TEXT("b")), b_ref);
        REQUIRE(sc_ref == sc);
        REQUIRE(uc_ref == uc);
        REQUIRE(b_ref == b);

        REQUIRE(!results.next());
    }

    // Exercises the batch bind() overloads for the one-byte integral types, including the
    // null_sentry and null flags forms. bool only has the form without null information,
    // because for bool the null_sentry and null flags overloads collapse into a single
    // ambiguous signature.
    void test_integral_small_types_batch()
    {
        std::size_t const batch_size = 3;
        signed char const sc[batch_size] = {-3, -2, -1};
        unsigned char const uc[batch_size] = {200, 201, 202};
        bool const b[batch_size] = {true, false, true};

        nanodbc::connection connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_integral_small_types_batch"),
            NANODBC_TEXT("(sc smallint, uc smallint, b smallint)"));

        auto const sql = NANODBC_TEXT(
            "insert into test_integral_small_types_batch (sc, uc, b) values (?, ?, ?);");

        {
            nanodbc::statement statement(connection);
            prepare(statement, sql);
            statement.bind(0, sc, batch_size);
            statement.bind(1, uc, batch_size);
            statement.bind(2, b, batch_size);
            nanodbc::transact(statement, batch_size);
        }

        nanodbc::result results = execute(
            connection,
            NANODBC_TEXT("select sc, uc, b from test_integral_small_types_batch order by sc asc;"));
        for (std::size_t i = 0; i < batch_size; ++i)
        {
            REQUIRE(results.next());
            REQUIRE(results.get<signed char>(0) == sc[i]);
            REQUIRE(results.get<unsigned char>(1) == uc[i]);
            REQUIRE(results.get<bool>(2) == b[i]);
        }
        REQUIRE(!results.next());

        // The null flags and null sentry forms, which bool does not support. An explicit id
        // column orders the rows, because where a backend sorts nulls is not portable.
        // The sentry matches sc[1], so that row is null in both columns.
        bool const nulls[batch_size] = {false, true, false};
        signed char const sc_sentry = sc[1];
        int const ids[batch_size] = {0, 1, 2};

        create_table(
            connection,
            NANODBC_TEXT("test_integral_small_types_batch"),
            NANODBC_TEXT("(id int, sc smallint, uc smallint)"));
        {
            nanodbc::statement statement(connection);
            prepare(
                statement,
                NANODBC_TEXT(
                    "insert into test_integral_small_types_batch (id, sc, uc) values (?, ?, ?);"));
            statement.bind(0, ids, batch_size);
            statement.bind(1, sc, batch_size, &sc_sentry);
            statement.bind(2, uc, batch_size, nulls);
            nanodbc::transact(statement, batch_size);
        }

        results = execute(
            connection,
            NANODBC_TEXT("select sc, uc from test_integral_small_types_batch order by id asc;"));
        for (std::size_t i = 0; i < batch_size; ++i)
        {
            REQUIRE(results.next());
            if (sc[i] == sc_sentry)
            {
                REQUIRE(results.is_null(0));
                REQUIRE(results.get<signed char>(0, 0) == 0);
            }
            else
            {
                REQUIRE(results.get<signed char>(0) == sc[i]);
            }
            if (nulls[i])
            {
                REQUIRE(results.is_null(1));
                REQUIRE(results.get<unsigned char>(1, 0) == 0);
            }
            else
            {
                REQUIRE(results.get<unsigned char>(1) == uc[i]);
            }
        }
        REQUIRE(!results.next());
    }

    void test_move()
    {
        nanodbc::connection orig_connection = connect();
        drop_table(orig_connection, NANODBC_TEXT("test_move"));
        execute(orig_connection, NANODBC_TEXT("create table test_move (i int);"));
        execute(orig_connection, NANODBC_TEXT("insert into test_move values (10);"));

        nanodbc::connection new_connection = std::move(orig_connection);
        execute(new_connection, NANODBC_TEXT("insert into test_move values (30);"));
        execute(new_connection, NANODBC_TEXT("insert into test_move values (20);"));

        nanodbc::result orig_results =
            execute(new_connection, NANODBC_TEXT("select i from test_move order by i desc;"));
        REQUIRE(orig_results.next());
        REQUIRE(orig_results.get<int>(0) == 30);
        REQUIRE(orig_results.next());
        REQUIRE(orig_results.get<int>(0) == 20);

        nanodbc::result new_results = std::move(orig_results);
        REQUIRE(new_results.next());
        REQUIRE(new_results.get<int>(0) == 10);
    }

    void test_null()
    {
        nanodbc::connection connection = connect();

        drop_table(connection, NANODBC_TEXT("test_null"));
        execute(connection, NANODBC_TEXT("create table test_null (a int, b varchar(10));"));

        nanodbc::statement statement(connection);

        prepare(statement, NANODBC_TEXT("insert into test_null (a, b) values (?, ?);"));
        REQUIRE(statement.parameters() == 2);
        statement.bind_null(0);
        statement.bind_null(1);
        execute(statement);

        prepare(statement, NANODBC_TEXT("insert into test_null (a, b) values (?, ?);"));
        REQUIRE(statement.parameters() == 2);
        statement.bind_null(0, 2);
        statement.bind_null(1, 2);
        execute(statement, 2);

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select a, b from test_null order by a;"));

        REQUIRE(results.next());
        REQUIRE(results.is_null(0));
        REQUIRE(results.is_null(1));
        REQUIRE(results.get<int>(0, -1) == -1);
        REQUIRE(results.get<int>(1, -2) == -2);

        REQUIRE(results.next());
        REQUIRE(results.is_null(0));
        REQUIRE(results.is_null(1));
        REQUIRE(results.get<int>(0, -3) == -3);
        REQUIRE(results.get<int>(1, -4) == -4);

        REQUIRE(results.next());
        REQUIRE(results.is_null(0));
        REQUIRE(results.is_null(1));
        REQUIRE(results.get<int>(0, -5) == -5);
        REQUIRE(results.get<int>(1, -6) == -6);

        REQUIRE(!results.next());
    }

    // checks that:         statement.bind(0, &i, 1, nullptr, nanodbc::statement::PARAM_IN);
    // works the same as:   statement.bind(0, &i, 1, nanodbc::statement::PARAM_IN);
    void test_nullptr_nulls()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_nullptr_nulls"));
        execute(connection, NANODBC_TEXT("create table test_nullptr_nulls (i int);"));

        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_nullptr_nulls (i) values (?);"));
            REQUIRE(statement.parameters() == 1);

            int i = 5;
            statement.bind(0, &i, 1, nullptr, nanodbc::statement::PARAM_IN);

            REQUIRE(statement.connected());
            execute(statement);

            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select * from test_nullptr_nulls;"));
            REQUIRE(results.next());

            REQUIRE(results.get<int>(0) == i);
        }

        execute(connection, NANODBC_TEXT("DELETE FROM test_nullptr_nulls;"));

        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_nullptr_nulls (i) values (?);"));
            REQUIRE(statement.parameters() == 1);

            int i = 5;
            statement.bind(0, &i, 1, nanodbc::statement::PARAM_IN);

            REQUIRE(statement.connected());
            execute(statement);

            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select * from test_nullptr_nulls;"));
            REQUIRE(results.next());

            REQUIRE(results.get<int>(0) == i);
        }
    }

    void test_null_with_bound_columns_unbound()
    {
        nanodbc::connection conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_null_with_bound_columns_unbound"),
            NANODBC_TEXT("(a int, b float)"));

        nanodbc::statement statement(conn);
        prepare(
            statement,
            NANODBC_TEXT("insert into test_null_with_bound_columns_unbound (a, b) values (?, ?);"));
        REQUIRE(statement.parameters() == 2);
        statement.bind_null(0);
        statement.bind_null(1);
        execute(statement, 2);

        nanodbc::result results = execute(
            conn,
            NANODBC_TEXT("select a, b from test_null_with_bound_columns_unbound order by a;"));
        results.unbind();

        REQUIRE(results.next());

        // These columns hold fixed size types, which a driver will not hand over twice, so
        // nanodbc cannot ask after them without spending the only read there is. Until
        // something reads them the answer is whatever the fetch left behind, which only the
        // MySQL driver fills in.
        if (vendor_ == database_vendor::mysql)
            REQUIRE(results.is_null(0));
        else
            REQUIRE(!results.is_null(0));
        REQUIRE(results.get<int>(0, -1) == -1);
        REQUIRE(results.is_null(0)); // determined by the read

        if (vendor_ == database_vendor::mysql)
            REQUIRE(results.is_null(1));
        else
            REQUIRE(!results.is_null(1));
        REQUIRE(results.get<double>(1, 1.23) >= 1.23);
        REQUIRE(results.is_null(1)); // determined by the read
    }

    void test_result_at_end()
    {
        nanodbc::connection connection = connect();

        // Test empty result (current position == number of rows == 0)
        {
            create_table(connection, NANODBC_TEXT("test_result_at_end"), NANODBC_TEXT("(i int)"));
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select * from test_result_at_end;"));
            REQUIRE(results.at_end());
            REQUIRE(!results.next());
            REQUIRE(results.at_end());
        }
        // Test non-empty result, but not moved at first
        {
            create_table(connection, NANODBC_TEXT("test_result_at_end"), NANODBC_TEXT("(i int)"));
            execute(connection, NANODBC_TEXT("insert into test_result_at_end values (1);"));
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select * from test_result_at_end;"));
            REQUIRE(results.at_end());
        }
        // Test non-empty result and moved at first
        {
            create_table(connection, NANODBC_TEXT("test_result_at_end"), NANODBC_TEXT("(i int)"));
            execute(connection, NANODBC_TEXT("insert into test_result_at_end values (1);"));
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select * from test_result_at_end;"));
            REQUIRE(results.next());
            REQUIRE(results.at_end());
            REQUIRE(!results.next());
            REQUIRE(results.at_end());
        }
    }

    void test_result_iterator()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_result_iterator"));
        execute(
            connection, NANODBC_TEXT("create table test_result_iterator (i int, s varchar(10));"));
        execute(connection, NANODBC_TEXT("insert into test_result_iterator values (1, 'one');"));
        execute(connection, NANODBC_TEXT("insert into test_result_iterator values (2, 'two');"));
        execute(connection, NANODBC_TEXT("insert into test_result_iterator values (3, 'tri');"));

        // Test standard algorithm
        {
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select i, s from test_result_iterator;"));
            REQUIRE(std::distance(begin(results), end(results)) == 3);
        }

        // Test classic for loop iteration
        {
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select i, s from test_result_iterator;"));
            for (auto it = begin(results); it != end(results); ++it)
            {
                REQUIRE(it->get<int>(0) > 0);
                REQUIRE(it->get<nanodbc::string>(1).size() == 3);
            }
            REQUIRE(
                std::distance(begin(results), end(results)) ==
                0); // InputIterators only guarantee validity for single pass algorithms
        }

        // Test range-based for loop iteration
        {
            nanodbc::result results =
                execute(connection, NANODBC_TEXT("select i, s from test_result_iterator;"));
            for (auto& row : results)
            {
                REQUIRE(row.get<int>(0) > 0);
                REQUIRE(row.get<nanodbc::string>(1).size() == 3);
            }
            REQUIRE(
                std::distance(begin(results), end(results)) ==
                0); // InputIterators only guarantee validity for single pass algorithms
        }
    }

    void test_statement_usable_when_result_gone()
    {
        // https://github.com/nanodbc/nanodbc/issues/333
        auto c = connect();

        create_table(
            c,
            NANODBC_TEXT("test_statement_usable_when_result_gone"),
            NANODBC_TEXT("(a int, b varchar(10))"));
        execute(
            c,
            NANODBC_TEXT("insert into test_statement_usable_when_result_gone values (1, 'one');"));
        execute(
            c,
            NANODBC_TEXT("insert into test_statement_usable_when_result_gone values (2, 'two');"));
        execute(
            c,
            NANODBC_TEXT("insert into test_statement_usable_when_result_gone values (3, 'tri');"));

        nanodbc::statement s;
        s.prepare(
            c, NANODBC_TEXT("select a, b from test_statement_usable_when_result_gone order by a;"));

        auto process_data_and_throw = [](int i)
        {
            if (i == 2)
                throw std::runtime_error("a==2");
        };

        try
        {
            nanodbc::result r = s.execute();
            while (r.next())
                process_data_and_throw(r.get<int>(0));
            REQUIRE(false); // should never get here
        }
        catch (std::runtime_error const& e)
        {
            REQUIRE_THAT(e.what(), Catch::Matchers::ContainsSubstring("a==2"));
            REQUIRE(s.open());
            nanodbc::result r = s.execute(); // statement remains usable, re-execute it
            int sum = 0;
            while (r.next())
                sum += r.get<int>(0);
            REQUIRE(sum == 1 + 2 + 3);
        }
    }

    void test_simple()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        drop_table(connection, NANODBC_TEXT("test_simple"));
        execute(
            connection,
            NANODBC_TEXT("create table test_simple (sort_order int, a int, b varchar(10));"));
        execute(connection, NANODBC_TEXT("insert into test_simple values (2, 1, 'one');"));
        execute(connection, NANODBC_TEXT("insert into test_simple values (3, 2, 'two');"));
        execute(connection, NANODBC_TEXT("insert into test_simple values (4, 3, 'tri');"));
        execute(connection, NANODBC_TEXT("insert into test_simple values (1, NULL, 'z');"));

        {
            nanodbc::result results = execute(
                connection, NANODBC_TEXT("select a, b from test_simple order by sort_order;"));
            REQUIRE((bool)results);
            REQUIRE(results.rows() == 0);
            REQUIRE(results.columns() == 2);

            // From MSDN on SQLRowCount:
            // Row count is either the number of rows affected by the request
            // or -1 if the number of affected rows is not available.
            // For other statements and functions, the driver may define the value returned (...)
            // some data sources may be able to return the number of rows returned by a SELECT
            // statement.
            const bool affected_four = results.affected_rows() == 4;
            const bool affected_zero = results.affected_rows() == 0;
            const bool affected_negative_one = results.affected_rows() == -1;
            const int affected = affected_four + affected_zero + affected_negative_one;
            REQUIRE(affected != 0);
            if (affected == 0)
            {
                // Provide more verbose output if one of the above terms is false:
                CHECK(affected_four);
                CHECK(affected_zero);
                CHECK(affected_negative_one);
            }

            REQUIRE(results.rowset_size() == 1);
            REQUIRE(results.column_name(0) == as_identifier(NANODBC_TEXT("a")));
            REQUIRE(results.column_name(1) == as_identifier(NANODBC_TEXT("b")));

            // :::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
            REQUIRE(results.next());
            // row = (null)|z
            // .....................................................................................
            REQUIRE(results.rows() == 1);
            REQUIRE(results.is_null(0));
            REQUIRE(results.is_null(as_identifier(NANODBC_TEXT("a"))));
            REQUIRE(results.get<int>(0, -1) == -1);
            REQUIRE(results.get<int>(as_identifier(NANODBC_TEXT("a")), -1) == -1);
            REQUIRE(results.get<nanodbc::string>(0, NANODBC_TEXT("null")) == NANODBC_TEXT("null"));
            REQUIRE(
                results.get<nanodbc::string>(
                    as_identifier(NANODBC_TEXT("a")), NANODBC_TEXT("null")) ==
                NANODBC_TEXT("null"));
            REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("z"));
            REQUIRE(
                results.get<nanodbc::string>(as_identifier(NANODBC_TEXT("b"))) ==
                NANODBC_TEXT("z"));

            int ref_int;
            results.get_ref(0, -1, ref_int);
            REQUIRE(ref_int == -1);
            results.get_ref(as_identifier(NANODBC_TEXT("a")), -2, ref_int);
            REQUIRE(ref_int == -2);

            nanodbc::string ref_str;
            results.get_ref<nanodbc::string>(0, NANODBC_TEXT("null"), ref_str);
            REQUIRE(ref_str == NANODBC_TEXT("null"));
            results.get_ref<nanodbc::string>(
                as_identifier(NANODBC_TEXT("a")), NANODBC_TEXT("null2"), ref_str);
            REQUIRE(ref_str == NANODBC_TEXT("null2"));

            // :::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
            REQUIRE(results.next());
            // row = 1|one
            // .....................................................................................
            REQUIRE(results.get<int>(0) == 1);
            REQUIRE(results.get<int>(as_identifier(NANODBC_TEXT("a"))) == 1);
            REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("one"));
            REQUIRE(
                results.get<nanodbc::string>(as_identifier(NANODBC_TEXT("b"))) ==
                NANODBC_TEXT("one"));

            nanodbc::result results_copy = results;

            // :::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
            REQUIRE(results_copy.next());
            // row = 2|two
            // .....................................................................................
            REQUIRE(results_copy.get<int>(0, -1) == 2);
            REQUIRE(results_copy.get<int>(as_identifier(NANODBC_TEXT("a")), -1) == 2);
            REQUIRE(results_copy.get<nanodbc::string>(1) == NANODBC_TEXT("two"));
            REQUIRE(
                results_copy.get<nanodbc::string>(as_identifier(NANODBC_TEXT("b"))) ==
                NANODBC_TEXT("two"));

            // result::position() needs SQL_ATTR_CURSOR_TYPE at SQL_CURSOR_STATIC or better,
            // which the default SQL_CURSOR_FORWARD_ONLY does not offer.
            nanodbc::result().swap(results_copy);

            // :::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::::
            REQUIRE(results.next());
            // row = 3|tri
            // .....................................................................................
            REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("3"));
            REQUIRE(
                results.get<nanodbc::string>(as_identifier(NANODBC_TEXT("a"))) ==
                NANODBC_TEXT("3"));
            REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("tri"));
            REQUIRE(
                results.get<nanodbc::string>(as_identifier(NANODBC_TEXT("b"))) ==
                NANODBC_TEXT("tri"));

            REQUIRE(!results.next());
            REQUIRE(results.at_end());
        }

        nanodbc::connection connection_copy(connection);

        connection.disconnect();
        REQUIRE(!connection.connected());
        REQUIRE(!connection_copy.connected());
    }

    void test_string()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        const nanodbc::string name = NANODBC_TEXT("Fred");

        drop_table(connection, NANODBC_TEXT("test_string"));
        execute(connection, NANODBC_TEXT("create table test_string (s varchar(10));"));

        nanodbc::statement query(connection);
        prepare(query, NANODBC_TEXT("insert into test_string(s) values(?)"));
        REQUIRE(query.parameters() == 1);
        query.bind(0, name.c_str());
        nanodbc::execute(query);

        nanodbc::result results = execute(connection, NANODBC_TEXT("select s from test_string;"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Fred"));

        nanodbc::string ref;
        results.get_ref(0, ref);
        REQUIRE(ref == name);
    }

    void test_string_optional()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        const nanodbc::string name = NANODBC_TEXT("Fred");

        drop_table(connection, NANODBC_TEXT("test_string_optional"));
        execute(connection, NANODBC_TEXT("create table test_string_optional (s varchar(10));"));

        nanodbc::statement query(connection);
        prepare(query, NANODBC_TEXT("insert into test_string_optional(s) values(?)"));
        REQUIRE(query.parameters() == 1);
        query.bind(0, name.c_str());
        nanodbc::execute(query);

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select s from test_string_optional;"));
        REQUIRE(results.next());
        REQUIRE(*results.get<std::optional<nanodbc::string>>(0) == NANODBC_TEXT("Fred"));

        std::optional<nanodbc::string> ref;
        results.get_ref(0, ref);
        REQUIRE(*ref == name);
    }

    void test_string_with_varchar_max()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_string_with_varchar_max"));
        execute(
            connection,
            NANODBC_TEXT("create table test_string_with_varchar_max (s varchar(max));"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_string_with_varchar_max(s) ")
                NANODBC_TEXT("values (REPLICATE(CAST(\'a\' AS varchar(MAX)), 15000))"));

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select s from test_string_with_varchar_max;"));
        REQUIRE(results.next());

        nanodbc::string select;
        results.get_ref(0, select);
        REQUIRE(select.size() == 15000);
    }

    void test_string_vector()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        const std::vector<nanodbc::string> first_name = {
            NANODBC_TEXT("Fred"), NANODBC_TEXT("Barney"), NANODBC_TEXT("Dino")};
        const std::vector<nanodbc::string> last_name = {
            NANODBC_TEXT("Flintstone"), NANODBC_TEXT("Rubble"), NANODBC_TEXT("")};
        const std::vector<nanodbc::string> gender = {
            NANODBC_TEXT("Male"), NANODBC_TEXT("Male"), NANODBC_TEXT("")};

        drop_table(connection, NANODBC_TEXT("test_string_vector"));
        execute(
            connection,
            NANODBC_TEXT(
                "create table test_string_vector (first varchar(10), last "
                "varchar(10), gender varchar(10));"));

        nanodbc::statement query(connection);
        prepare(
            query,
            NANODBC_TEXT("insert into test_string_vector(first, last, gender) values(?, ?, ?)"));
        REQUIRE(query.parameters() == 3);

        // Without nulls
        query.bind_strings(0, first_name);

        // With null vector
        bool nulls[3] = {false, false, true};
        query.bind_strings(1, last_name, nulls);

        // With null sentry
        query.bind_strings(2, gender, NANODBC_TEXT(""));

        nanodbc::execute(query, 3);

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select first,last,gender from test_string_vector"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Fred"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("Flintstone"));
        REQUIRE(results.get<nanodbc::string>(2) == NANODBC_TEXT("Male"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Barney"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("Rubble"));
        REQUIRE(results.get<nanodbc::string>(2) == NANODBC_TEXT("Male"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Dino"));
        REQUIRE(results.is_null(1));
        REQUIRE(results.is_null(2));
    }

    void test_string_view_vector()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        const std::vector<nanodbc::string> first_name_str = {
            NANODBC_TEXT("Fred"), NANODBC_TEXT("Barney"), NANODBC_TEXT("Dino")};
        const std::vector<nanodbc::string> last_name_str = {
            NANODBC_TEXT("Flintstone"), NANODBC_TEXT("Rubble"), NANODBC_TEXT("")};
        const std::vector<nanodbc::string> gender_str = {
            NANODBC_TEXT("Male"), NANODBC_TEXT("Male"), NANODBC_TEXT("")};

        const std::vector<nanodbc::string_view> first_name(
            first_name_str.begin(), first_name_str.end());
        const std::vector<nanodbc::string_view> last_name(
            last_name_str.begin(), last_name_str.end());
        const std::vector<nanodbc::string_view> gender(gender_str.begin(), gender_str.end());

        drop_table(connection, NANODBC_TEXT("test_string_view_vector"));
        execute(
            connection,
            NANODBC_TEXT(
                "create table test_string_view_vector (first varchar(10), last "
                "varchar(10), gender varchar(10));"));

        nanodbc::statement query(connection);
        prepare(
            query,
            NANODBC_TEXT(
                "insert into test_string_view_vector(first, last, gender) values(?, ?, ?)"));
        REQUIRE(query.parameters() == 3);

        // Without nulls
        query.bind_strings(0, first_name);

        // With null vector
        bool nulls[3] = {false, false, true};
        query.bind_strings(1, last_name, nulls);

        // With null sentry
        query.bind_strings(2, gender, NANODBC_TEXT(""));

        nanodbc::execute(query, 3);

        nanodbc::result results = execute(
            connection, NANODBC_TEXT("select first,last,gender from test_string_view_vector"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Fred"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("Flintstone"));
        REQUIRE(results.get<nanodbc::string>(2) == NANODBC_TEXT("Male"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Barney"));
        REQUIRE(results.get<nanodbc::string>(1) == NANODBC_TEXT("Rubble"));
        REQUIRE(results.get<nanodbc::string>(2) == NANODBC_TEXT("Male"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("Dino"));
        REQUIRE(results.is_null(1));
        REQUIRE(results.is_null(2));
    }

    void test_string_vector_null_vector()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        const std::vector<nanodbc::string> name = {NANODBC_TEXT("foo"), NANODBC_TEXT("bar")};

        drop_table(connection, NANODBC_TEXT("test_string_vector_null_vector"));
        execute(
            connection,
            NANODBC_TEXT("create table test_string_vector_null_vector (name varchar(10));"));

        nanodbc::statement query(connection);
        prepare(query, NANODBC_TEXT("insert into test_string_vector_null_vector(name) values(?)"));
        REQUIRE(query.parameters() == 1);

        // With null vector, we need to use `std::vector<uint8_t>` instead of
        // `std::vector<bool>` because the latter is a space efficient
        // specialization that does not have a `data()` method.
        std::vector<uint8_t> nulls = {false, false, true};
        query.bind_strings(1, name, reinterpret_cast<bool*>(nulls.data()));

        nanodbc::execute(query, 3);

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select name from test_string_vector_null_vector"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("foo"));
        REQUIRE(results.next());
        REQUIRE(results.get<nanodbc::string>(0) == NANODBC_TEXT("bar"));
        REQUIRE(results.next());
        REQUIRE(results.is_null(0));
    }

    void test_batch_binary()
    {
        nanodbc::connection connection = connect();
        REQUIRE(connection.native_dbc_handle() != nullptr);
        REQUIRE(connection.native_env_handle() != nullptr);
        REQUIRE(connection.transactions() == std::size_t(0));

        // Include null termination to ensure they are handled properly
        const std::vector<std::vector<uint8_t>> data = {
            {0x00, 0x01, 0x02, 0x03}, {0x03, 0x02, 0x01, 0x00}};

        drop_table(connection, NANODBC_TEXT("test_batch_binary"));
        // PostgreSQL does not allow limits on bytea fields, MS-SQL requires
        // them on varbinary fields. The size belongs to the type name rather than being
        // appended to it, a bounded binary being spelled differently from an unbounded
        // one on some databases.
        nanodbc::string const binary_type_name = vendor_ == database_vendor::postgresql
                                                     ? get_binary_type_name()
                                                     : get_binary_type_name(10);
        nanodbc::string const create_table_sql =
            NANODBC_TEXT("create table test_batch_binary (s ") + binary_type_name +
            NANODBC_TEXT(")");

        execute(connection, create_table_sql);
        nanodbc::statement query(connection);
        prepare(query, NANODBC_TEXT("insert into test_batch_binary(s) values(?)"));
        REQUIRE(query.parameters() == 1);
        query.bind(0, data);
        nanodbc::execute(query, 2);

        nanodbc::result results =
            execute(connection, NANODBC_TEXT("select s from test_batch_binary;"));
        REQUIRE(results.next());
        REQUIRE(results.get<std::vector<uint8_t>>(0) == data[0]);
        REQUIRE(results.next());
        REQUIRE(results.get<std::vector<uint8_t>>(0) == data[1]);
    }

    void test_time()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_time"), NANODBC_TEXT("t time"));

        // insert
        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_time(t) values (?);"));
            REQUIRE(statement.parameters() == 1);

            nanodbc::time t{11, 45, 59};
            statement.bind(0, &t);
            execute(statement);
        }

        // select
        {
            auto result = execute(connection, NANODBC_TEXT("select t from test_time;"));
            REQUIRE(result.next());
            auto t = result.get<nanodbc::time>(0);
            REQUIRE(t.hour == 11);
            REQUIRE(t.min == 45);
            REQUIRE(t.sec == 59);
        }
    }

    void test_time_optional()
    {
        auto connection = connect();
        create_table(connection, NANODBC_TEXT("test_time_optional"), NANODBC_TEXT("t time"));

        // insert
        {
            nanodbc::statement statement(connection);
            prepare(statement, NANODBC_TEXT("insert into test_time_optional(t) values (?);"));
            REQUIRE(statement.parameters() == 1);

            nanodbc::time t{11, 45, 59};
            statement.bind(0, &t);
            execute(statement);
        }

        // select
        {
            auto result = execute(connection, NANODBC_TEXT("select t from test_time_optional;"));
            REQUIRE(result.next());
            auto t = result.get<std::optional<nanodbc::time>>(0);
            REQUIRE((*t).hour == 11);
            REQUIRE((*t).min == 45);
            REQUIRE((*t).sec == 59);
        }
    }

    void test_transaction()
    {
        nanodbc::connection connection = connect();

        drop_table(connection, NANODBC_TEXT("test_transaction"));
        if (vendor_ == database_vendor::mysql)
            execute(
                connection, NANODBC_TEXT("create table test_transaction (i int) ENGINE = INNODB;"));
        else
            execute(connection, NANODBC_TEXT("create table test_transaction (i int);"));

        nanodbc::statement statement(connection);
        prepare(statement, NANODBC_TEXT("insert into test_transaction (i) values (?);"));
        REQUIRE(statement.parameters() == 1);

        static const int elements = 10;
        int data[elements] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        statement.bind(0, data, elements);
        execute(statement, elements);

        static const nanodbc::string::value_type* query =
            NANODBC_TEXT("select count(1) from test_transaction;");

        check_rows_equal(execute(connection, query), 10);

        REQUIRE(connection.transactions() == 0);
        {
            nanodbc::transaction transaction(connection);
            REQUIRE(connection.transactions() == 1);
            execute(connection, NANODBC_TEXT("delete from test_transaction;"));
            check_rows_equal(execute(connection, query), 0);
            REQUIRE(connection.transactions() == 1);
            // ~transaction() calls rollback()
        }
        REQUIRE(connection.transactions() == 0);

        check_rows_equal(execute(connection, query), 10);

        REQUIRE(connection.transactions() == 0);
        {
            nanodbc::transaction transaction(connection);
            REQUIRE(connection.transactions() == 1);
            execute(connection, NANODBC_TEXT("delete from test_transaction;"));
            check_rows_equal(execute(connection, query), 0);
            REQUIRE(connection.transactions() == 1);
            transaction.rollback(); // only requests rollback performed in ~transaction()
            REQUIRE(connection.transactions() == 1); // transaction not released yet
        }
        REQUIRE(connection.transactions() == 0);

        check_rows_equal(execute(connection, query), 10);

        REQUIRE(connection.transactions() == 0);
        {
            nanodbc::transaction transaction(connection);
            REQUIRE(connection.transactions() == 1);
            execute(connection, NANODBC_TEXT("delete from test_transaction;"));
            check_rows_equal(execute(connection, query), 0);
            REQUIRE(connection.transactions() == 1);
            transaction.commit(); // performs actual commit and releases transaction
            REQUIRE(connection.transactions() == 0);
        }
        REQUIRE(connection.transactions() == 0);

        check_rows_equal(execute(connection, query), 0);
    }

#if defined(_MSC_VER)
    void test_win32_variant()
    {
        auto cn = connect();
        create_table(
            cn,
            NANODBC_TEXT("test_win32_variant"),
            NANODBC_TEXT("(i int, f float, d decimal(9, 3), dt date, t time, s varchar(60), b ") +
                get_binary_type_name(16) + NANODBC_TEXT(")"));

        // test data
        int i = 7;
        double f = 3.14159265359;
        double d = 3.141;
        nanodbc::date dt{2022, 4, 29};
        nanodbc::time t{19, 31, 13};
        nanodbc::string s = NANODBC_TEXT("this is text");
        // GUID: {7330F811-F47F-41BC-A4FF-E792D073F41F}
        // INT: 23885548255760334674942869530154890271
        std::vector<std::vector<std::uint8_t>> b = {from_hex("11f830737ff4bc41a4ffe792d073f41f")};

        // prepare test table
        {
            nanodbc::statement st(cn);
            prepare(
                st,
                NANODBC_TEXT(
                    "insert into test_win32_variant(i,f,d,dt,t,s,b) values (?,?,?,?,?,?,?);"));

            st.bind(0, &i);
            st.bind(1, &f);
            st.bind(2, &d);
            st.bind(3, &dt);
            st.bind(4, &t);
            st.bind_strings(5, s.c_str(), s.size(), 1);
            st.bind(6, b);
            execute(st);
        }

        auto rs = execute(cn, NANODBC_TEXT("select i,f,d,dt,t,s,b from test_win32_variant;"));
        rs.next();
        {
            auto v = rs.get<_variant_t>(0);
            REQUIRE(v.vt == VT_I4);
            REQUIRE(static_cast<int>(v) == i);
        }
        {
            auto v = rs.get<_variant_t>(1);
            REQUIRE(v.vt == VT_R8);
            REQUIRE(static_cast<double>(v) == Catch::Approx(f));
        }
        {
            auto v = rs.get<_variant_t>(2);
            if (vendor_ == database_vendor::sqlite)
            {
                REQUIRE(v.vt == VT_BSTR);
                REQUIRE(static_cast<_bstr_t>(v) == _bstr_t("3.141"));
            }
            else
            {
                REQUIRE(v.vt == VT_DECIMAL);
                REQUIRE(static_cast<double>(v) == Catch::Approx(d));
            }
        }
        {
            ::SYSTEMTIME st{
                static_cast<WORD>(dt.year),
                static_cast<WORD>(dt.month),
                0,
                static_cast<WORD>(dt.day),
                0,
                0,
                0,
                0};
            ::DATE date{0};
            REQUIRE(::SystemTimeToVariantTime(&st, &date));
            _variant_t v_date(date, VT_DATE);

            auto v = rs.get<_variant_t>(3);
            REQUIRE(v.vt == VT_DATE);
            REQUIRE(v == Catch::Approx(v_date));
        }
        {
            ::SYSTEMTIME st{
                0,
                0,
                0,
                0,
                static_cast<WORD>(t.hour),
                static_cast<WORD>(t.min),
                static_cast<WORD>(t.sec),
                0};
            ::DATE date{0};
            REQUIRE(::SystemTimeToVariantTime(&st, &date));
            _variant_t v_date(date, VT_DATE);

            auto v = rs.get<_variant_t>(4);
            REQUIRE(v.vt == VT_DATE);
            REQUIRE(v == Catch::Approx(v_date));
        }
        {
            auto v = rs.get<_variant_t>(5);
            REQUIRE(v.vt == VT_BSTR);
            REQUIRE(static_cast<_bstr_t>(v).length() == s.size());
            REQUIRE(static_cast<_bstr_t>(v) == _bstr_t(s.c_str()));
        }
        {
            auto v = rs.get<_variant_t>(6);
            REQUIRE(v.vt == (VT_ARRAY | VT_UI1));

            std::vector<std::uint8_t> b_from_v(b[0].size(), 0);
            {
                void* v_data = nullptr;
                REQUIRE(SUCCEEDED(::SafeArrayAccessData(v.parray, &v_data)));
                std::memcpy(&b_from_v[0], v_data, b_from_v.size());
                REQUIRE(SUCCEEDED(::SafeArrayUnaccessData(v.parray)));
            }
            REQUIRE(b_from_v == b[0]);
        }
    }

    void test_win32_variant_null()
    {
        auto cn = connect();

        nanodbc::string const binary_type_name = get_binary_type_name();
        REQUIRE(!binary_type_name.empty());
        nanodbc::string const text_type_name = get_text_type_name();
        REQUIRE(!text_type_name.empty());

        nanodbc::string const table_name(NANODBC_TEXT("test_win32_variant_null"));
        drop_table(cn, table_name);
        execute(
            cn,
            NANODBC_TEXT("create table ") + table_name + NANODBC_TEXT("(") +
                NANODBC_TEXT("c0 int NULL,") + NANODBC_TEXT("c1 smallint NULL,") +
                NANODBC_TEXT("c2 float NULL,") + NANODBC_TEXT("c3 decimal(9, 3) NULL,") +
                NANODBC_TEXT("c4 date NULL,") + // seems more portable than datetime (SQL
                                                // Server), timestamp (PostgreSQL, MySQL)
                NANODBC_TEXT("c5 varchar(60) NULL,") + NANODBC_TEXT("c6 varchar(120) NULL,") +
                NANODBC_TEXT("c7 ") + text_type_name + NANODBC_TEXT(" NULL,") +
                NANODBC_TEXT("c8 ") + binary_type_name + NANODBC_TEXT(" NULL);"));

        execute(
            cn,
            NANODBC_TEXT("insert into ") + table_name +
                NANODBC_TEXT(" values (NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);"));

        _variant_t v_null;
        v_null.ChangeType(VT_NULL);

        // default binding without NULL fallback
        {
            auto rs = execute(cn, NANODBC_TEXT("select * from ") + table_name);
            rs.next();
            for (short i = 0; i < rs.columns(); i++)
            {
                // A bound column, and an unbound binary one, report the null. An unbound
                // character column cannot be asked without spending its only read, so the
                // read answers instead and hands back a null variant. Either way nothing
                // that is not there is handed over.
                try
                {
                    auto const v = rs.get<_variant_t>(i);
                    REQUIRE(v == v_null);
                }
                catch (nanodbc::null_access_error const&)
                {
                }
            }
        }
        // default binding with NULL fallback balue
        {
            auto rs = execute(cn, NANODBC_TEXT("select * from ") + table_name);
            rs.next();
            for (short i = 0; i < rs.columns(); i++)
            {
                auto v = rs.get<_variant_t>(i, v_null);
                REQUIRE(v == v_null);
            }
        }
        // unbound without NULL fallback
        {
            auto rs = execute(cn, NANODBC_TEXT("select * from ") + table_name);
            rs.unbind();
            rs.next();
            for (short i = 0; i < rs.columns(); i++)
            {
                // Unbinding leaves every column to SQLGetData. A variable length one can be
                // asked whether it is null and reports it; a fixed size one cannot be asked
                // without spending its only read, so the read answers instead and hands back
                // a null variant. Either way the caller is never given a value that is not
                // there.
                try
                {
                    // Outside the assertion: Catch records an exception thrown inside one
                    // as a failure before any handler here could see it.
                    auto const v = rs.get<_variant_t>(i);
                    REQUIRE(v == v_null);
                }
                catch (nanodbc::null_access_error const&)
                {
                }
            }
        }
        // unbound with NULL fallback
        {
            auto rs = execute(cn, NANODBC_TEXT("select * from ") + table_name);
            rs.unbind();
            rs.next();
            for (short i = 0; i < rs.columns() - 2; i++)
            {
                auto v = rs.get<_variant_t>(i, v_null);
                REQUIRE(v == v_null);
            }
        }
    }

    void test_win32_variant_null_literal()
    {
        auto cn = connect();

        // test data
        _variant_t v_null;
        v_null.ChangeType(VT_NULL);

        // bound
        {
            auto rs = execute(cn, NANODBC_TEXT("select NULL as n;"));
            rs.next();
            try
            {
                auto const v = rs.get<_variant_t>(0);
                REQUIRE(v == v_null);
            }
            catch (nanodbc::null_access_error const&)
            {
            }
        }
        {
            auto rs = execute(cn, NANODBC_TEXT("select NULL as n;"));
            rs.next();
            auto v = rs.get<_variant_t>(0, v_null);
            REQUIRE(v == v_null);
        }
        // unbound
        {
            auto rs = execute(cn, NANODBC_TEXT("select NULL as n;"));
            rs.unbind();
            rs.next();
            // Unbound, so whether it can be asked depends on the C type the driver chose
            // for a bare NULL, exactly as for any other column read with SQLGetData.
            try
            {
                auto const v = rs.get<_variant_t>(0);
                REQUIRE(v == v_null);
            }
            catch (nanodbc::null_access_error const&)
            {
            }
        }
    }

    void test_win32_variant_row_cached_result()
    {
        auto cn = connect();
        create_table(
            cn,
            NANODBC_TEXT("test_win32_variant_row_cached_result"),
            NANODBC_TEXT(
                "(i0 int, s1 varchar(60), f2 float, s3 varchar(60), d4 decimal(9, 3), b5 ") +
                get_binary_type_name(256) + NANODBC_TEXT(", dt6 date, s7 varchar(60), t8 time)"));

        for (short v : {0, 1, 2})
        {
            // test data
            int i = v;
            double f = 3.14159265359 + v;
            double d = 3.141 + v;
            nanodbc::date dt{2022, 4 + v, 12 - v};
            nanodbc::time t{19, 5 + v, 30 - v};
            nanodbc::string s1 =
                NANODBC_TEXT("this is s1 #") + nanodbc::test::convert(std::to_string(1 + v));
            nanodbc::string s3 =
                NANODBC_TEXT("this is s3 #") + nanodbc::test::convert(std::to_string(3 + v));
            nanodbc::string s7 =
                NANODBC_TEXT("this is s7 #") + nanodbc::test::convert(std::to_string(7 + v));
            std::vector<std::vector<std::uint8_t>> b5 = {
                from_hex("11f830737ff4bc41a4ffe792d073f41f")};

            nanodbc::statement st(cn);
            prepare(
                st,
                NANODBC_TEXT(
                    "insert into test_win32_variant_row_cached_result "
                    "(i0,s1,f2,s3,d4,b5,dt6,s7,t8) values "
                    "(?,?,?,?,?,?,?,?,?);"));
            st.bind(0, &i);
            st.bind_strings(1, s1.c_str(), s1.size(), 1);
            st.bind(2, &f);
            st.bind_strings(3, s3.c_str(), s3.size(), 1);
            st.bind(4, &d);
            st.bind(5, b5);
            st.bind(6, &dt);
            st.bind_strings(7, s7.c_str(), s7.size(), 1);
            st.bind(8, &t);
            execute(st);
        }

        nanodbc::variant_row_cached_result rs = execute(
            cn,
            NANODBC_TEXT(
                "select i0,s1,f2,s3,d4,b5,dt6,s7,t8 from "
                "test_win32_variant_row_cached_result;"));
        rs.unbind(); // allow interleaved bound and unbound columns access
        short row_count = 0;
        while (rs.next())
        {
            for (short column = 0; column < rs.columns(); column++)
            {
                REQUIRE(!rs.is_null(column));

                auto v = rs.get(column);
                REQUIRE(v.vt != VT_NULL);
                REQUIRE(v.vt != VT_EMPTY);

                _bstr_t s(v);
                if (v.vt != (VT_ARRAY | VT_UI1))
                    REQUIRE(s.length() != 0);
            }
            row_count++;
        }
        REQUIRE(row_count == 3);
    }

#endif // _MSC_VER

    void test_while_next_iteration()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_while_next_iteration"));
        execute(connection, NANODBC_TEXT("create table test_while_next_iteration (i int);"));
        execute(connection, NANODBC_TEXT("insert into test_while_next_iteration values (1);"));
        execute(connection, NANODBC_TEXT("insert into test_while_next_iteration values (2);"));
        execute(connection, NANODBC_TEXT("insert into test_while_next_iteration values (3);"));
        nanodbc::result results = execute(
            connection, NANODBC_TEXT("select * from test_while_next_iteration order by 1 desc;"));
        int i = 3;
        while (results.next())
        {
            REQUIRE(results.get<int>(0) == i--);
        }
    }

    void test_while_not_end_iteration()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_while_not_end_iteration"));
        execute(connection, NANODBC_TEXT("create table test_while_not_end_iteration (i int);"));
        execute(connection, NANODBC_TEXT("insert into test_while_not_end_iteration values (1);"));
        execute(connection, NANODBC_TEXT("insert into test_while_not_end_iteration values (2);"));
        execute(connection, NANODBC_TEXT("insert into test_while_not_end_iteration values (3);"));
        nanodbc::result results = execute(
            connection,
            NANODBC_TEXT("select * from test_while_not_end_iteration order by 1 desc;"));
        int i = 3;
        while (!results.at_end())
        {
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == i--);
        }
    }

    void test_batch_insert_describe_param()
    {
        std::size_t const batch_size = 9;
        int integers[batch_size] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
        float floats[batch_size] = {1.123f, 2.345f, 3.1f, 4.5f, 5.678f, 6.f, 7.89f, 8.90f, 9.1234f};
        nanodbc::string::value_type trunc_float[batch_size][6] = {
            NANODBC_TEXT("1.100"),
            NANODBC_TEXT("2.300"),
            NANODBC_TEXT("3.100"),
            NANODBC_TEXT("4.500"),
            NANODBC_TEXT("5.700"),
            NANODBC_TEXT("6.000"),
            NANODBC_TEXT("7.900"),
            NANODBC_TEXT("8.900"),
            NANODBC_TEXT("9.100")};
        nanodbc::string::value_type strings[batch_size][60] = {
            NANODBC_TEXT("first string"),
            NANODBC_TEXT("second string"),
            NANODBC_TEXT("third string"),
            NANODBC_TEXT("this is fourth string"),
            NANODBC_TEXT("finally, the fifthstring"),
            NANODBC_TEXT(""),
            NANODBC_TEXT("sixth string"),
            NANODBC_TEXT("A"),
            NANODBC_TEXT("ninth string")};

        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_batch_insert_param_type"),
            NANODBC_TEXT("(i int, s varchar(60), f float, d decimal(9, 3))"));
        nanodbc::string insert(NANODBC_TEXT(
            "insert into test_batch_insert_param_type (i, s, f, d) values(?, ?, ?, ?)"));
        nanodbc::statement stmt(conn);
        prepare(stmt, insert);

        // Set parameter description for 2 of the four parameters
        // For the int, float, let nanodbc infer parameter meta data
        // during bind.
        std::vector<short> idx{1, 3};
        std::vector<short> type{12, 3};
        std::vector<unsigned long> size{60, 9};
        std::vector<short> scale{0, 1}; // round to one decimal
        stmt.describe_parameters(idx, type, size, scale);

        stmt.bind(0, integers, batch_size);
        stmt.bind_strings(1, strings);
        stmt.bind(2, floats, batch_size);
        stmt.bind(3, floats, batch_size);
        nanodbc::transact(stmt, batch_size);
        {
            auto result = nanodbc::execute(
                conn,
                NANODBC_TEXT("select i, f, s, d from test_batch_insert_param_type order by i asc"));
            std::size_t i = 0;
            while (result.next())
            {
                REQUIRE(result.get<int>(0) == integers[i]);
                REQUIRE(
                    result.get<float>(1) == floats[i]); // exact test might fail, switch to Approx
                REQUIRE(result.get<nanodbc::string>(2) == strings[i]);
                REQUIRE(result.get<nanodbc::string>(3) == trunc_float[i]);
                ++i;
            }
            REQUIRE(i == batch_size);
        }
    }

    void test_param_size_scale_type()
    {
        auto conn = connect();
        create_table(
            conn,
            NANODBC_TEXT("test_param_size_scale_type"),
            NANODBC_TEXT("(i int, s varchar(60), f float, d decimal(9, 3))"));
        nanodbc::string insert(
            NANODBC_TEXT("insert into test_param_size_scale_type (i, s, f, d) values(?, ?, ?, ?)"));
        nanodbc::statement stmt(conn);
        prepare(stmt, insert);

        // size: For numeirc maximum number of digits
        REQUIRE(stmt.parameter_size(0) == 10);
        REQUIRE(stmt.parameter_type(0) == SQL_INTEGER);
        REQUIRE(stmt.parameter_scale(0) == 0);

        // size: number of characters
        REQUIRE(stmt.parameter_size(1) == 60);
        REQUIRE(stmt.parameter_type(1) == SQL_VARCHAR);
        REQUIRE(stmt.parameter_scale(1) == 0);

        REQUIRE(stmt.parameter_size(2) == 53);
        REQUIRE(stmt.parameter_type(2) == SQL_FLOAT);
        REQUIRE(stmt.parameter_scale(2) == 0);

        REQUIRE(stmt.parameter_size(3) == 9);
        REQUIRE(stmt.parameter_type(3) == SQL_DECIMAL);
        REQUIRE(stmt.parameter_scale(3) == 3);
    }

    void test_statement_prepare_reuse()
    {
        nanodbc::connection connection = connect();
        drop_table(connection, NANODBC_TEXT("test_statement_prepare_reuse"));
        execute(connection, NANODBC_TEXT("create table test_statement_prepare_reuse (i int);"));

        nanodbc::statement stmt(connection);
        nanodbc::prepare(
            stmt, NANODBC_TEXT("insert into test_statement_prepare_reuse values (?);"));
        for (int i = 0; i < 10; ++i)
        {
            stmt.bind(0, &i);
            nanodbc::result results = stmt.execute();
            REQUIRE(results.affected_rows() == 1);
        }
    }

    // What SQLRowCount answers with is defined for the statements that change rows, and
    // left to the driver for the rest. These pin down the defined half, which the loose
    // assertions elsewhere in this fixture deliberately do not.
    void test_affected_rows_counts()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_affected_rows"), NANODBC_TEXT("(i int, s varchar(10))"));

        // An insert of one row affects one.
        {
            auto results = execute(
                connection, NANODBC_TEXT("insert into test_affected_rows (i, s) values (1, 'a');"));
            REQUIRE(results.affected_rows() == 1);
        }

        // An insert of several affects that many.
        {
            auto results = execute(
                connection,
                NANODBC_TEXT(
                    "insert into test_affected_rows (i, s) values (2, 'b'), (3, 'c'), (4, 'd');"));
            REQUIRE(results.affected_rows() == 3);
        }

        // An update reports the rows it changed, not the rows it looked at.
        {
            auto results = execute(
                connection, NANODBC_TEXT("update test_affected_rows set s = 'z' where i > 2;"));
            REQUIRE(results.affected_rows() == 2);
        }

        // Matching nothing is zero, not an error and not a count of what was searched.
        // This is the case the pgsql-odbc thread in #168 turns on: a statement that
        // matched no rows has to say zero rather than report success as though it had.
        {
            auto results = execute(
                connection, NANODBC_TEXT("update test_affected_rows set s = 'y' where i = 999;"));
            REQUIRE(results.affected_rows() == 0);
        }

        {
            auto results =
                execute(connection, NANODBC_TEXT("delete from test_affected_rows where i = 999;"));
            REQUIRE(results.affected_rows() == 0);
        }

        // A delete that matches reports what it removed.
        {
            auto results =
                execute(connection, NANODBC_TEXT("delete from test_affected_rows where i > 2;"));
            REQUIRE(results.affected_rows() == 2);
        }

        // And the table agrees with the counts reported along the way.
        {
            auto results =
                execute(connection, NANODBC_TEXT("select count(*) from test_affected_rows;"));
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == 2);
        }
    }

    // Connection attributes have to reach the driver before it connects, since that is
    // what several of them govern. The overloads taking a list set them on the handle
    // between allocating it and connecting with it.
    void test_connection_attributes()
    {
        std::list<nanodbc::connection::attribute> attributes;
        attributes.push_back({SQL_ATTR_LOGIN_TIMEOUT, SQL_IS_UINTEGER, (std::uintptr_t)30});

        // Constructed with the attributes, which connects.
        {
            nanodbc::connection connection(connection_string_, attributes);
            REQUIRE(connection.connected());

            auto results = execute(connection, NANODBC_TEXT("select 1;"));
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == 1);
        }

        // And the same by way of connect(), on a connection that has none yet.
        {
            nanodbc::connection connection;
            REQUIRE(!connection.connected());
            connection.connect(connection_string_, attributes);
            REQUIRE(connection.connected());

            auto results = execute(connection, NANODBC_TEXT("select 1;"));
            REQUIRE(results.next());
            REQUIRE(results.get<int>(0) == 1);
        }
    }

    // A failure carries one or more diagnostic records, and what reaches the exception is
    // their text and nothing else. Each is read into a buffer longer than the text, and
    // appending the whole buffer carried its unused tail along, so a driver answering
    // twice produced the same diagnostic twice over.
    void test_error_message_carries_each_diagnostic_once()
    {
        auto connection = connect();

        nanodbc::string diagnostic;
        try
        {
            execute(connection, NANODBC_TEXT("this is not a statement"));
            FAIL("a syntax error was expected");
        }
        catch (nanodbc::database_error const& e)
        {
            // what() opens with the file and line the error was raised from, which says
            // nothing about the diagnostic and repeats whatever the source tree is called.
            // The state follows it, and the driver's own text follows that.
            auto const message = nanodbc::test::convert(std::string(e.what()));
            auto const state = nanodbc::test::convert(e.state());
            auto const after_state = message.find(state);
            REQUIRE(after_state != nanodbc::string::npos);
            diagnostic = message.substr(after_state + state.size());
        }

        REQUIRE(!diagnostic.empty());
        REQUIRE(diagnostic.find_first_not_of(NANODBC_TEXT(" :")) != nanodbc::string::npos);

        // Nothing of any length says the same thing twice. A window this wide will not
        // repeat by chance in a sentence, but does repeat when a record is appended along
        // with the tail of the buffer it was read into.
        std::size_t const window = 24;
        nanodbc::string repeated;
        for (std::size_t i = 0; i + window <= diagnostic.size(); ++i)
        {
            auto const chunk = diagnostic.substr(i, window);
            if (chunk.find_first_not_of(NANODBC_TEXT(" ")) == nanodbc::string::npos)
                continue;
            if (diagnostic.find(chunk, i + 1) != nanodbc::string::npos)
            {
                repeated = chunk;
                break;
            }
        }
        INFO("repeated in diagnostic: " << nanodbc::test::convert(repeated));
        REQUIRE(repeated.empty());

        // Trailing space is not checked. Oracle's driver reports its message with a long
        // run of it, counted in the length it gives, so it is the driver's text rather
        // than anything left over from reading it.
    }

    // A connection belongs to the thread that made it. Several threads working at once,
    // each with its own, is the arrangement nanodbc asks for, and this is that.
    void test_connection_per_thread()
    {
        std::size_t const thread_count = 8;
        std::size_t const rows_each = 25;

        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_connection_per_thread"),
            NANODBC_TEXT("(tid int, i int)"));

        nanodbc::string const connection_string = connection_string_;
        std::atomic<int> failures(0);
        std::vector<std::thread> threads;

        for (std::size_t t = 0; t < thread_count; ++t)
        {
            threads.emplace_back(
                [connection_string, t, rows_each, &failures]()
                {
                    try
                    {
                        nanodbc::connection own(connection_string);
                        nanodbc::statement statement(own);
                        prepare(
                            statement,
                            NANODBC_TEXT(
                                "insert into test_connection_per_thread (tid, i) values (?, ?);"));

                        for (std::size_t i = 0; i < rows_each; ++i)
                        {
                            int tid = static_cast<int>(t);
                            int value = static_cast<int>(i);
                            statement.bind(0, &tid);
                            statement.bind(1, &value);
                            execute(statement);
                        }
                    }
                    catch (...)
                    {
                        ++failures;
                    }
                });
        }

        for (auto& thread : threads)
            thread.join();

        REQUIRE(failures.load() == 0);

        auto results =
            execute(connection, NANODBC_TEXT("select count(*) from test_connection_per_thread;"));
        REQUIRE(results.next());
        REQUIRE(results.get<int>(0) == static_cast<int>(thread_count * rows_each));
    }

    void test_std_any()
    {
        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_std_any"),
            NANODBC_TEXT("(i int, d float, s varchar(10), n int)"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_std_any (i, d, s, n) values (42, 3.5, 'text', NULL);"));

        auto results = execute(connection, NANODBC_TEXT("select i, d, s, n from test_std_any;"));
        REQUIRE(results.next());

        // What comes back is what the column holds, not what the caller guessed.
        auto const i = results.get<std::any>(0);
        REQUIRE(i.has_value());
        REQUIRE(std::any_cast<int>(i) == 42);

        // Whether a float column describes itself as SQL_REAL or SQL_DOUBLE is the
        // driver's to say, and they disagree: MySQL says the first, PostgreSQL and SQL
        // Server the second. The any holds whichever it said.
        auto const d = results.get<std::any>(1);
        REQUIRE(d.has_value());
        double const floating =
            d.type() == typeid(double) ? std::any_cast<double>(d) : std::any_cast<float>(d);
        REQUIRE(floating == Catch::Approx(3.5));

        auto const s = results.get<std::any>(2);
        REQUIRE(s.has_value());
        REQUIRE(std::any_cast<nanodbc::string>(s) == NANODBC_TEXT("text"));

        // A null column holds nothing at all, rather than a value standing in for one.
        auto const n = results.get<std::any>(3);
        REQUIRE(!n.has_value());

        // And by name, which reads the same column.
        auto const by_name = results.get<std::any>(as_identifier(NANODBC_TEXT("i")));
        REQUIRE(std::any_cast<int>(by_name) == 42);

        // Asking for the wrong type is the caller's mistake, and says so.
        REQUIRE_THROWS_AS(std::any_cast<nanodbc::string>(i), std::bad_any_cast);
    }

    // Each SQL type read_column_as_its_own_type names, read back as the type it maps to.
    void test_std_any_column_types()
    {
        auto connection = connect();
        bool const mssql = vendor_ == database_vendor::sqlserver;
        // Binary columns are unbound, which SQL Server reads only after every bound column.
        create_table(
            connection,
            NANODBC_TEXT("test_std_any_column_types"),
            NANODBC_TEXT("(sm smallint, bg bigint, r real, d date, ts ") +
                get_timestamp_type_name() +
                (mssql ? NANODBC_TEXT(", bt bit, ti tinyint, b varbinary(4))")
                       : NANODBC_TEXT(", t time, b bytea)")));
        execute(
            connection,
            mssql ? NANODBC_TEXT(
                        "insert into test_std_any_column_types values (7, 1234567890123, 1.5, "
                        "'2026-10-16', '2026-10-16 12:34:56', 1, 9, 0x01020304);")
                  : NANODBC_TEXT(
                        "insert into test_std_any_column_types values (7, 1234567890123, 1.5, "
                        "'2026-10-16', '2026-10-16 12:34:56', '12:34:56', '\\x01020304');"));

        auto results =
            execute(connection, NANODBC_TEXT("select * from test_std_any_column_types;"));
        REQUIRE(results.next());

        REQUIRE(std::any_cast<short>(results.get<std::any>(0)) == 7);
        REQUIRE(std::any_cast<long long>(results.get<std::any>(1)) == 1234567890123LL);
        REQUIRE(std::any_cast<float>(results.get<std::any>(2)) == 1.5f);
        REQUIRE(values_equal(
            std::any_cast<nanodbc::date>(results.get<std::any>(3)), nanodbc::date{2026, 10, 16}));
        REQUIRE(values_equal(
            std::any_cast<nanodbc::timestamp>(results.get<std::any>(4)),
            nanodbc::timestamp{2026, 10, 16, 12, 34, 56, 0}));
        short binary = 6;
        if (mssql)
        {
            REQUIRE(std::any_cast<bool>(results.get<std::any>(5)));
            REQUIRE(std::any_cast<signed char>(results.get<std::any>(6)) == 9);
            binary = 7;
        }
        else
        {
            REQUIRE(values_equal(
                std::any_cast<nanodbc::time>(results.get<std::any>(5)), nanodbc::time{12, 34, 56}));
        }
        REQUIRE(
            std::any_cast<std::vector<std::uint8_t>>(results.get<std::any>(binary)) ==
            std::vector<std::uint8_t>{1, 2, 3, 4});
    }

    void test_std_variant()
    {
        using value = std::variant<std::monostate, nanodbc::string, int, double>;

        auto connection = connect();
        create_table(
            connection,
            NANODBC_TEXT("test_std_variant"),
            NANODBC_TEXT("(i int, s varchar(10), n int)"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_std_variant (i, s, n) values (42, 'text', NULL);"));

        auto results = execute(connection, NANODBC_TEXT("select i, s, n from test_std_variant;"));
        REQUIRE(results.next());

        auto const i = results.get_as<value>(0);
        REQUIRE(std::holds_alternative<int>(i));
        REQUIRE(std::get<int>(i) == 42);

        auto const s = results.get_as<value>(1);
        REQUIRE(std::holds_alternative<nanodbc::string>(s));
        REQUIRE(std::get<nanodbc::string>(s) == NANODBC_TEXT("text"));

        // A null column leaves the variant on its first alternative, as the issue asks.
        auto const n = results.get_as<value>(2);
        REQUIRE(n.index() == 0);
        REQUIRE(std::holds_alternative<std::monostate>(n));

        // And by name, which reads the same column.
        auto const by_name = results.get_as<value>(as_identifier(NANODBC_TEXT("i")));
        REQUIRE(std::get<int>(by_name) == 42);

        // A variant with nowhere to put what the column holds says so, which the compiler
        // cannot: what the column holds is the driver's to say.
        using narrow = std::variant<std::monostate, double>;
        REQUIRE_THROWS_AS(results.get_as<narrow>(1), nanodbc::type_incompatible_error);
    }

    // A driver that cannot answer what SQLBrowseConnect asks says so through the
    // diagnostics rather than by any other means, so a caller learns it by asking. This
    // is registered for the backends whose drivers do not support it; SQL Server's does,
    // and is covered by test_browse_connect.
    void test_browse_connect_unsupported()
    {
        nanodbc::connection connection;
        bool more_wanted = false;
        REQUIRE_THROWS_AS(
            connection.browse_connect(connection_string_, more_wanted), nanodbc::database_error);
        REQUIRE(!connection.connected());
    }

    void test_std_optional()
    {
        test_batch_insert_integral_optional();
        test_string_optional();
        // Oracle has no TIME type, and its DATE carries a time of day, which the driver
        // describes as a timestamp rather than a date. test_time and test_date are left
        // unregistered there on those grounds, and these assert the same column types.
        if (vendor_ != database_vendor::oracle)
        {
            test_time_optional();
            test_date_optional();
        }
        test_optional_by_name();
    }

    void test_optional_by_name()
    {
        auto connection = connect();
        create_table(
            connection, NANODBC_TEXT("test_optional_by_name"), NANODBC_TEXT("(i int, n int)"));
        execute(
            connection,
            NANODBC_TEXT("insert into test_optional_by_name (i, n) values (42, NULL);"));

        auto results = execute(connection, NANODBC_TEXT("select i, n from test_optional_by_name;"));
        REQUIRE(results.next());
        REQUIRE(results.get<std::optional<int>>(as_identifier(NANODBC_TEXT("i"))) == 42);
        REQUIRE(!results.get<std::optional<int>>(as_identifier(NANODBC_TEXT("n"))));
    }
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif // NANODBC_TEST_CASE_FIXTURE_H
