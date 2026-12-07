.. _use:

##############################################################################
Use
##############################################################################

In order to use the nanodbc library, add ``nanodbc/nanodbc.h`` and ``nanodbc/nanodbc.cpp`` source files to your project. On Visual C++, ``nanodbc/variant_row_cached_result.h`` and ``nanodbc/variant_row_cached_result.cpp`` come along with them; they are built only there, as they depend on ``_variant_t``.

Alternatively, you can build the library with CMake as static or shared library and add it to your project as linker input.

Add ``#include <nanodbc/nanodbc.h>`` in source files where you wish to use nanodbc functions and classes.

The entirety of nanodbc can be found within the single ``nanodbc`` namespace.

Strings are ``nanodbc::string``, which is ``std::string`` unless the library was built with ``NANODBC_ENABLE_UNICODE``, and string literals passed to nanodbc are wrapped in ``NANODBC_TEXT``, which selects the matching literal prefix. Writing both makes the code build either way, see :ref:`iODBC and unixODBC <unicode>` below.

******************************************************************************
Quickstart
******************************************************************************

.. code-block:: cpp

  #include <nanodbc/nanodbc.h>

  #include <cstdlib>
  #include <exception>
  #include <iostream>

  int main() try
  {
    auto const connstr = NANODBC_TEXT("..."); // an ODBC connection string to your database
    nanodbc::connection conn(connstr);
    nanodbc::execute(conn, NANODBC_TEXT("create table t (i int)"));
    nanodbc::execute(conn, NANODBC_TEXT("insert into t values (1)"));

    auto result = nanodbc::execute(conn, NANODBC_TEXT("select i from t"));
    while (result.next())
    {
      std::cout << result.get<int>(0) << std::endl;
    }
    return EXIT_SUCCESS;
  }
  catch (std::exception const& e)
  {
      std::cerr << e.what() << std::endl;
      return EXIT_FAILURE;
  }

.. _unicode:

******************************************************************************
iODBC and unixODBC
******************************************************************************

Notes about using nanodbc with `iODBC`_ and `unixODBC`_ in Unix systems.

On Windows, ``sizeof(wchar_t) == sizeof(SQLWCHAR) == 2``. On Unix, ``sizeof(wchar_t) == 4``.

On unixODBC, ``sizeof(SQLWCHAR) == 2``. On iODBC, ``sizeof(SQLWCHAR) == sizeof(wchar_t) == 4``.

This leads to incompatible ABIs between applications and drivers. If building against iODBC and the build option ``NANODBC_ENABLE_UNICODE`` is ``ON``, then ``nanodbc::string`` will be ``std::u32string``.

In every other Unicode build it is a 2-byte string: ``std::wstring`` on Visual C++, ``std::u16string`` elsewhere. With ``NANODBC_ENABLE_UNICODE`` left ``OFF``, which is the default, it is plain ``std::string``.

The nanodbc continuous integration tests run with `GitHub Actions`_. The build platform does not make available a Unicode-enabled iODBC driver. As such there is no guarantee that tests will pass in entirety on a system using iODBC. Our recommendation is to use unixODBC.

If you must use iODBC, consider disabling Unicode mode in nanodbc build configuration to avoid ``wchar_t`` issues, see :ref:`build`.

******************************************************************************
Non-ASCII text
******************************************************************************

In a narrow build, which is the default, text crosses between nanodbc and the driver as bytes in whatever the client character set happens to be, and a character that set cannot represent does not survive the trip. On Linux with unixODBC and a driver that exports only the wide functions, such as ODBC Driver 18 for SQL Server, the driver manager converts using the process locale, which is ``C`` until the program calls ``setlocale``, so non-ASCII column names, connection strings and messages come out wrong unless the program has selected a UTF-8 locale. On Windows it is the system ANSI codepage, so a character outside the basic multilingual plane is lost in both directions. Build with ``NANODBC_ENABLE_UNICODE`` set to ``ON`` to exchange UTF-16 with the driver instead.

To keep ``std::string`` but have it hold UTF-8 whatever the locale, build with ``NANODBC_ENABLE_UTF8=ON``. nanodbc then calls the wide ODBC functions and converts statement text, connection strings, column names, catalog names and diagnostic messages between UTF-8 and UTF-16 itself. Values in ``nchar`` and ``nvarchar`` columns read as ``std::string`` are UTF-8 as well. Values in narrow columns, and narrow parameters, are still converted by the driver.

Statement text is the more fragile of the two, because unlike a bound parameter it reaches the driver with neither a length nor a type. Bind values as parameters rather than writing them into statement text.

******************************************************************************
Batches and multiple result sets
******************************************************************************

A batch of statements returns one result set per statement, in order, and the counts from ``INSERT``, ``UPDATE`` and ``DELETE`` count as result sets of their own. ``execute`` hands back the first of them, so a batch that modifies rows before selecting any arrives positioned on a count, which has no columns and no rows to read. Calling ``next()`` on it raises ``24000 Invalid cursor state`` rather than returning the rows the ``SELECT`` produced.

``result::next_result`` moves to the following result set:

.. code-block:: cpp

  #include <nanodbc/nanodbc.h>

  #include <cstdlib>
  #include <exception>
  #include <iostream>

  int main() try
  {
    nanodbc::connection conn(NANODBC_TEXT("..."));
    auto results = nanodbc::execute(conn, NANODBC_TEXT(
      "declare @t table (id int); "
      "insert into @t values (1), (2); "
      "select id from @t;"));

    results.next_result(); // past the insert's count, onto the select's rows
    while (results.next())
    {
      std::cout << results.get<int>(0) << std::endl;
    }
    return EXIT_SUCCESS;
  }
  catch (std::exception const& e)
  {
      std::cerr << e.what() << std::endl;
      return EXIT_FAILURE;
  }

On SQL Server, ``SET NOCOUNT ON`` withholds the counts instead, leaving the rows as the only result set and removing the need to step over anything.

******************************************************************************
Dates and times as strings
******************************************************************************

A string bound to a date, time or timestamp parameter is read by the driver, which accepts the literals ODBC spells out and little else: ``yyyy-mm-dd``, ``hh:mm:ss`` and ``yyyy-mm-dd hh:mm:ss[.f...]``, a space between date and time and no time zone offset. That form is the portable one and every driver here stores it correctly.

ISO 8601 looks close enough to pass and is not. Given ``2020-09-03T15:27:38-02:00``, the PostgreSQL driver stores ``2020-09-03 00:00:00`` and reports success, the ``T`` having stopped it reading the time, with nothing in the return code or the diagnostics to say so. SQL Server refuses the same value outright. Writing it as ``2020-09-03 15:27:38`` stores the time on both.

Binding a ``nanodbc::timestamp`` avoids the question, since it carries its fields rather than a spelling of them.

******************************************************************************
Binding null
******************************************************************************

A parameter is bound as null with ``bind_null()``, or, for a batch, by handing ``bind()`` something that says which of the values are null: a sentry value that stands for one, or an array of flags in step with the values.

``std::optional`` says it for itself, and ``bind()`` and ``bind_strings()`` take one directly, so the caller need not tell a value and its absence apart:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <optional>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        std::optional<int> const age; // holding nothing

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into people (age) values (?)"));
        stmt.bind(0, age); // the value, or null where there is none
        execute(stmt);
    }

The batch forms read the values and which of them are null out of the one vector, where the flags overload asks for two kept in step:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <optional>
    #include <vector>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        std::vector<std::optional<int>> const ages{31, std::nullopt, 47};
        std::vector<std::optional<nanodbc::string>> const names{
            NANODBC_TEXT("ada"), NANODBC_TEXT("grace"), std::nullopt};

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into people (age, name) values (?, ?)"));
        stmt.bind(0, ages);
        stmt.bind_strings(1, names);
        transact(stmt, ages.size());
    }

The values are copied into the statement, so the vector is free to go out of scope before it runs. The sentry and flag overloads remain, and are what to reach for where the values are already laid out as a plain array.

A sentry for binary values is handed over as a ``std::vector<std::uint8_t>``, and a value is null only where it has the sentry's length and bytes. The overloads taking the sentry as a bare pointer are deprecated: it carries no length, so each value is compared with as many of its bytes as the value is long, which reads past a sentry shorter than the longest value and counts a prefix of it as null.

Reading a column back the same way is ``get`` with a ``std::optional``, which holds nothing where the column was null rather than throwing ``null_access_error``:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <iostream>
    #include <optional>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        auto results = execute(conn, NANODBC_TEXT("select age from people"));
        while (results.next())
        {
            auto const age = results.get<std::optional<int>>(0);
            std::cout << (age ? std::to_string(*age) : "unknown") << '\n';
        }
    }

******************************************************************************
Batch parameters and how far they carry
******************************************************************************

Binding arrays and executing them as a batch sets ``SQL_ATTR_PARAMSET_SIZE``, and what happens next is the driver's to decide. A driver that implements array binding sends the sets together; one that does not is free to walk them, executing the statement once per set, and the ODBC API gives the caller no way to tell which it got.

The difference is large. Inserting 5000 rows of two columns, over a local network, at several batch sizes:

===============  ===================  ===================
Batch size       PostgreSQL (rows/s)  SQL Server (rows/s)
===============  ===================  ===================
1                4,322                858
10               21,887               7,480
100              29,043               52,731
1000             32,328               123,524
5000             33,051               140,003
===============  ===================  ===================

SQL Server's driver keeps gaining as the batch grows. The PostgreSQL driver stops gaining after a hundred or so, a batch fifty times larger buying another tenth, which is the shape of a driver walking the sets rather than sending them.

Where a driver walks them, a single statement carrying many rows is faster than many parameter sets — around thirteen times, in the same measurement. It costs the safety of bound parameters, so build it from values you trust or bind a smaller batch and accept the rate.

None of this applies to a database in the same process. SQLite has no round trip to save and shows no difference between the two.

******************************************************************************
Binding a batch held as rows
******************************************************************************

Parameters are bound a column at a time, an array to each marker, which is the shape the drivers take. Data usually arrives as rows instead, a struct to each, and turning one into the other means a vector per column and a loop to fill them.

``bind_rows`` does that. Each accessor names one parameter, in the order the markers appear, either as a pointer to a member or as anything callable with a row:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <vector>

    struct person
    {
        long id;
        nanodbc::string name;
    };

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        std::vector<person> people{{1, NANODBC_TEXT("Ada")}, {2, NANODBC_TEXT("Grace")}};

        nanodbc::statement stmt(conn);
        prepare(stmt, NANODBC_TEXT("insert into people (id, name) values (?, ?)"));
        bind_rows(stmt, people, &person::id, &person::name);
        execute(stmt, people.size());
    }

The values are copied into the statement, so the rows are free to go out of scope before it runs. The overloads of ``bind`` taking a pointer bind the caller's buffer instead, which has to stay alive and unchanged until execution.

An accessor yielding ``std::optional`` binds an absent value as null, which is how a nullable column is filled from a row that has no value for it.

What reaches the driver is a parameter array either way, so this is the same batch described above, and the same limits apply to how far it carries.

******************************************************************************
Reading a result other than forwards
******************************************************************************

``next()`` works on any result. ``first()``, ``last()``, ``prior()``, ``move()`` and ``skip()`` ask the driver to fetch somewhere other than the next row, and a cursor has to be able to scroll for that. ODBC does not give one by default, so the calls fail:

.. code-block:: text

    HY106: [Microsoft][ODBC Driver 18 for SQL Server]Fetch type out of range

``position()`` reporting zero comes from the same place.

The cursor type is a statement attribute, set before the statement runs:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <cstdint>
    #include <list>
    #include <sql.h>
    #include <sqlext.h>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));

        std::list<nanodbc::statement::attribute> attributes;
        attributes.push_back({SQL_ATTR_CURSOR_TYPE, 0, (std::uintptr_t)SQL_CURSOR_STATIC});

        nanodbc::statement stmt(conn, attributes);
        prepare(stmt, NANODBC_TEXT("select i from t order by i asc"));
        auto results = execute(stmt);

        results.last();
        results.prior();
        results.first();
        results.move(2);  // absolute, counted from one
    }

``SQL_CURSOR_STATIC`` takes a snapshot of the rows and scrolls over it. ``SQL_CURSOR_DYNAMIC`` and ``SQL_CURSOR_KEYSET_DRIVEN`` scroll as well and see later changes to differing degrees, at a cost the driver decides. A scrolling cursor is dearer than the forward only one, which is why it is not what you get without asking.

SQL Server, PostgreSQL, MySQL, SQLite and Oracle all honour ``SQL_CURSOR_STATIC`` through their ODBC drivers. A driver that cannot give the cursor asked for is free to substitute another and say so through ``SQLGetDiagRec`` rather than to fail, so a result that still will not scroll is worth checking the diagnostics for.

******************************************************************************
Reading many rows into containers
******************************************************************************

Results are read a row at a time, and there is no binding of output buffers to read a column straight into a container. What makes a read bulk is the rowset: ``execute`` takes the number of rows to fetch per round trip, and the driver fills that many at once while ``next()`` walks what it fetched.

``get_ref`` reads a column into a variable already to hand rather than returning a new one, which keeps a string's buffer in play across the loop instead of allocating one per row:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <string>
    #include <vector>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));

        // A thousand rows per round trip rather than one.
        auto results = execute(conn, NANODBC_TEXT("select a, b from t"), 1000);

        std::vector<nanodbc::string> a, b;
        nanodbc::string value;
        while (results.next())
        {
            results.get_ref(0, value);
            a.push_back(value);

            results.get_ref(1, value);
            b.push_back(value);
        }
    }

Reserving on the vectors is worth it where the row count is known or can be estimated, since the loop otherwise grows them as it goes.

The rowset size is what to vary if the read is slow. Its effect is the same as the one batch parameters have, described above: the round trip is what costs, and fetching a thousand rows in one is far cheaper than a thousand round trips. Sizes beyond a few thousand rarely pay for the memory they take, since the rowset is held in full.

``batch_ops`` sets the rowset size where a statement also carries parameters, so that the two are chosen separately.

******************************************************************************
Reading a long value in chunks
******************************************************************************

``get`` and ``get_ref`` return a value whole, so a document of tens of megabytes is all in memory before any of it can be used. ``get_chunks`` hands the value over as ``SQLGetData`` returns it instead, one buffer at a time, and returns ``false`` without calling back if it is null:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <fstream>
    #include <string>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        auto results = execute(conn, NANODBC_TEXT("select doc from t"));

        std::ofstream out("doc.json", std::ios::binary);
        while (results.next())
        {
            results.get_chunks<std::string>(
                0, [&](std::string const& chunk) { out.write(chunk.data(), chunk.size()); });
        }
    }

The chunks joined are what ``get<T>`` returns for the same column, for ``std::string``, ``wide_string`` and ``std::vector<std::uint8_t>``. Only an unbound column is read in pieces, which a long one always is. A bound column arrives as one chunk. A driver that does not report ``SQL_GD_ANY_COLUMN`` wants a long column read after the bound ones, which ``unbind()`` sidesteps by unbinding them all.

******************************************************************************
Setting connection attributes
******************************************************************************

Some ODBC connection attributes govern how the connection is made, so they have to reach the driver before it connects rather than after. The constructors and ``connect()`` overloads taking a list of attributes set them on the handle between allocating it and connecting with it:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <cstdint>
    #include <list>
    #include <sql.h>
    #include <sqlext.h>

    int main()
    {
        std::list<nanodbc::connection::attribute> attributes;
        attributes.push_back({SQL_ATTR_LOGIN_TIMEOUT, SQL_IS_UINTEGER, (std::uintptr_t)30});

        nanodbc::connection conn(NANODBC_TEXT("dsn"), attributes);

        // or, on a connection that has not connected yet
        nanodbc::connection other;
        other.connect(NANODBC_TEXT("dsn"), attributes);
    }

Allocating a connection and setting attributes on it by hand before calling ``connect()`` does not work, and is not meant to: ``connect()`` frees the handle it is given and allocates another, so anything set on the old one goes with it. The overloads above are how the ordering is expressed.

An attribute's value may be an integer, as a ``std::intptr_t`` or ``std::uintptr_t``, or a string or a binary buffer, which it holds for as long as the attribute lives.

Other attributes can change on a connection that is already open. ``set_attribute()`` sets one after connecting, for example to hand the driver a new access token with the ODBC 4.0 attributes ``SQL_ATTR_CREDENTIALS`` and ``SQL_ATTR_REFRESH_CONNECTION``, so the connection outlives the token it was opened with. Not every driver manager defines them yet, and the format of the credentials string is the driver's; the example uses the Databricks driver's. A string value is a ``std::string``, except where ``UNICODE`` is defined, as CMake does for Visual C++ builds with ``NANODBC_ENABLE_UNICODE``; there it is a ``nanodbc::string``:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <cstdint>
    #include <sql.h>
    #include <sqlext.h>
    #include <string>

    #ifndef SQL_ATTR_CREDENTIALS
    #define SQL_ATTR_CREDENTIALS 122
    #endif
    #ifndef SQL_ATTR_REFRESH_CONNECTION
    #define SQL_ATTR_REFRESH_CONNECTION 123
    #endif
    #ifndef SQL_REFRESH_NOW
    #define SQL_REFRESH_NOW -1
    #endif

    void renew(nanodbc::connection& conn, std::string const& token)
    {
        std::string const credentials = "Auth_AccessToken=" + token + ";";
    #ifdef UNICODE
        // The driver reads a wide string here. Copying each char is enough for an ASCII token.
        nanodbc::string const value(credentials.begin(), credentials.end());
    #else
        std::string const& value = credentials;
    #endif
        conn.set_attribute({SQL_ATTR_CREDENTIALS, SQL_NTS, value});
        conn.set_attribute(
            {SQL_ATTR_REFRESH_CONNECTION, SQL_IS_INTEGER, static_cast<std::intptr_t>(SQL_REFRESH_NOW)});
    }

******************************************************************************
Threads
******************************************************************************

A connection belongs to the thread that made it. Several threads working at once, each with a connection of its own, is the arrangement nanodbc is built for and needs no locking of its own:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <thread>
    #include <vector>

    int main()
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 8; ++t)
        {
            threads.emplace_back(
                []()
                {
                    nanodbc::connection conn(NANODBC_TEXT("dsn"));
                    nanodbc::statement stmt(conn);
                    prepare(stmt, NANODBC_TEXT("insert into t (i) values (?)"));
                    // ... bind and execute
                });
        }

        for (auto& thread : threads)
            thread.join();
    }

Each connection allocates an ODBC environment of its own, so nothing is shared between them and the driver sees one connection per thread, which is what a threading-enabled driver expects.

Sharing one connection between threads is a different matter, and nanodbc makes no guarantee about it. A ``connection``, a ``statement`` and a ``result`` are handles onto driver state; two threads using one at the same time is for the caller to synchronize. Every thread joining before the objects it used go out of scope is the caller's business too — a crash on shutdown is more often threads outliving what they captured than anything the driver did.

******************************************************************************
Binding without preparing
******************************************************************************

Binding a value asks the driver what the parameter is — its type, its size, its scale — through ``SQLDescribeParam``, and that needs a prepared statement. So a bind before ``prepare()`` fails:

.. code-block:: text

    HY010: [unixODBC][Driver Manager]Function sequence error

For a stored procedure whose parameters the caller already knows, preparing is a round trip spent asking a question with a known answer. ``describe_parameters`` supplies it instead, after which binding has nothing to ask and ``execute_direct`` runs the statement:

.. code-block:: cpp

    #include <nanodbc/nanodbc.h>
    #include <sql.h>
    #include <sqlext.h>
    #include <vector>

    int main()
    {
        nanodbc::connection conn(NANODBC_TEXT("dsn"));
        nanodbc::statement stmt(conn);

        std::vector<short> const index{0, 1};
        std::vector<short> const type{SQL_INTEGER, SQL_VARCHAR};
        std::vector<unsigned long> const size{10, 20};
        std::vector<short> const scale{0, 0};
        stmt.describe_parameters(index, type, size, scale);

        int const i = 7;
        nanodbc::string const s = NANODBC_TEXT("no prepare");
        stmt.bind(0, &i);
        stmt.bind(1, s.c_str());

        stmt.execute_direct(conn, NANODBC_TEXT("insert into t (i, s) values (?, ?)"));
    }

A description holds for as long as the statement does, so a statement executed repeatedly is described once. Describing only some of the parameters is allowed; the rest are asked about as usual, which then needs the statement prepared.

******************************************************************************
Examples
******************************************************************************

The programs under `example`_ are built by the ``examples`` target. Most of them take a connection string as their first argument. ``usage.cpp`` walks through most of the library:

.. literalinclude:: ../example/usage.cpp
   :language: cpp

The rest cover a topic apiece:

* ``northwind.cpp`` queries the Northwind sample database through a data source of that name, so it takes no argument.
* ``rowset_iteration.cpp`` fetches results a rowset at a time.
* ``table_schema.cpp`` reads catalog information, and takes a table name after the connection string, optionally followed by a schema name.
* ``table_valued_parameter.cpp`` binds a SQL Server table-valued parameter.
* ``empty.cpp`` is generated from ``empty.cpp.in`` on the first build and left untracked, as a place to try things out.

``example_unicode_utils.h``, which they share, is where the ``convert`` calls in the listing above come from: it converts between ``nanodbc::string`` and ``std::string`` so that the examples print the same way in either build.

.. _`GitHub Actions`: https://github.com/nanodbc/nanodbc/actions
.. _`example`: https://github.com/nanodbc/nanodbc/tree/main/example
.. _`iODBC`: http://www.iodbc.org
.. _`unixODBC`: http://www.unixodbc.org
