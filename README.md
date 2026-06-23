# CLIPlot

This repository is based on https://github.com/duckdb/extension-template, check it out if you want to build and ship your own DuckDB extension.

---

This extension, CLIPlot, allows you to generate Unicode-based plots directly inside the DuckDB CLI, using [incplot-lib](https://github.com/InCom-0/incplot-lib).

### Usage
> [!NOTE]
> Use any CLI mode (`.mode` setting) **other than `duckbox`**. For example, the `box` mode works well: `.mode box`
>
> This is because in `duckbox` mode, DuckDB will escape the ASCII "Escape" character, thereby stopping ANSI escape sequences from being interpreted that are used in the plots (for colored output).

Write any query with interesting 2D data you would like to plot. Aggregate the data to plot in one column,
with type `STRUCT(number, number)[]` or `STRUCT(varchar, number)[]` (for any numeric type `number`).
Each struct in the list corresponds to one x/y pair of values to be plotted.

Then, wrap your entire query in the `plot()` function:
```sql
FROM plot((
    -- Your query here
    -- Let PLOT_COLUMN_NAME be the name of the column with the plot data.
), col=<PLOT_COLUMN_NAME>, type=<PLOT_TYPE>, width=<WIDTH>, height=<HEIGHT>);
```

#### `plot()` Parameters
- A table of at least one column. All columns except the plot column will pass-through to output, though with each value repeated `n` times, with `n` being the number of lines occupied by the plot.

  The plot column will be replaced with a plot for each row of the input table. It must be present and, for an arbitrary numeric type `number`, hold either of
  - `STRUCT(number, number)[]`
  - `STRUCT(varchar, number)[]`
  
  If not specified otherwise, the last column in the table is used as plot column. 
  
  If a _named_ struct is used, such as `{'name1': val1, 'name2': val2}`, `'name1'` and `'name2'` will be used as the plot's axis labels. By default, the axis labels are `'x'` and `'y'`.

- `col`: `varchar`, optional. Name of the plot column. If this is specified, the column with the given name is used for plotting. Otherwise, the last column of the input table is used by default.

- `type`: `varchar`, optional. The plot type. Must be one of `bar`, `barhm`, `barhs`, `barv`, `barvm`, `line`, `scatter`, with `bar` being an alias for `barhs`. Default: `bar`.

  Note that `line` and `scatter` plots require a _numeric_ x-axis, so they don't work with the `STRUCT(varchar, number)[]` input type.

- `height`: `uinteger`, optional. The desired height of the plot, in terminal rows. Note that not all plot types will adhere to this parameter. Default: `13`.

- `width`: `uinteger`, optional. The desired width of the plot, in terminal columns. Note that not all plot types will adhere to this parameter. Default: `50`.

#### Example
```sql
CREATE OR REPLACE TABLE trig_vals(x double, kind varchar, val double);

INSERT INTO trig_vals(x, kind, val)
SELECT k / 10 * 3.14159 AS x,
       kind,
       CASE WHEN kind = 'sin' THEN sin(x)
            WHEN kind = 'cos' THEN cos(x)
       END
FROM   range(41) AS _(k),
       (VALUES ('sin'), ('cos')) AS __(kind);

-- +------+--------+-----------+
-- |   x  |  kind  |    val    |
-- +------+--------+-----------+
-- |    0 | 'sin'  |    sin(0) |
-- |    0 | 'cos'  |    cos(0) |
-- | π/10 | 'sin'  | sin(π/10) |
-- | π/10 | 'cos'  | cos(π/10) |
-- | ...  |  ...   |    ...    |
-- |  4π  | 'sin'  |   sin(4π) |
-- |  4π  | 'cos'  |   cos(4π) |
-- +------+--------+-----------+

-- Plot generation! Start with a simple sin scatter plot:
FROM plot((
    SELECT list((x, val)) AS "The Plot",
           'sin' AS kind
    FROM trig_vals
    WHERE kind = 'sin'
), type:=scatter, col:='The Plot', height=15, width=60);


-- Parameters are optional.
-- Multiple plots can be generated from multiple rows of the input table.
-- This input table will have 2 rows, 1 for each `kind`, so 2 plots are generated.
FROM plot((
    SELECT kind AS f,
           list({'x': x, 'f(x)': val}) AS plot,
    FROM trig_vals
    GROUP BY kind
    ORDER BY kind DESC
), type:=line);


-- Bar plot (default plot type), using strings as "keys":
FROM plot((
    VALUES ([('Oranges', 5), ('Apples', 7), ('Bananas', 3)])
)) AS _("Fruit Stock");
```

### Build steps
To build the extension manually, run:
```sh
make
```
The main binaries that will be built are:
```sh
./build/release/duckdb
./build/release/test/unittest
./build/release/extension/cliplot/cliplot.duckdb_extension
```
- `duckdb` is the binary for the duckdb shell with the extension code automatically loaded.
- `unittest` is the test runner of duckdb. Again, the extension is already linked into the binary.
- `cliplot.duckdb_extension` is the loadable binary as it would be distributed.

## Running the extension
To run the extension code, simply start the shell with `./build/release/duckdb`.

Now we can use the features from the extension directly in DuckDB. See the usage example from above!

## Running the tests
Different tests can be created for DuckDB extensions. The primary way of testing DuckDB extensions should be the SQL tests in `./test/sql`. These SQL tests can be run using:
```sh
make test
```

### Installing the deployed binaries
To install your extension binaries from S3, you will need to do two things. Firstly, DuckDB should be launched with the
`allow_unsigned_extensions` option set to true. How to set this will depend on the client you're using. Some examples:

CLI:
```shell
duckdb -unsigned
```

Python:
```python
con = duckdb.connect(':memory:', config={'allow_unsigned_extensions' : 'true'})
```

NodeJS:
```js
db = new duckdb.Database(':memory:', {"allow_unsigned_extensions": "true"});
```

Secondly, you will need to set the repository endpoint in DuckDB to the HTTP url of your bucket + version of the extension
you want to install. To do this run the following SQL query in DuckDB:
```sql
SET custom_extension_repository='bucket.s3.eu-west-1.amazonaws.com/cliplot/latest';
```
Note that the `/latest` path will allow you to install the latest extension version available for your current version of
DuckDB. To specify a specific version, you can pass the version instead.

After running these steps, you can install and load your extension using the regular INSTALL/LOAD commands in DuckDB:
```sql
INSTALL quack;
LOAD quack;
```

## Setting up CLion

### Opening project
Configuring CLion with this extension requires a little work. Firstly, make sure that the DuckDB submodule is available.
Then make sure to open `./duckdb/CMakeLists.txt` (so not the top level `CMakeLists.txt` file from this repo) as a project in CLion.
Now to fix your project path go to `tools->CMake->Change Project Root`([docs](https://www.jetbrains.com/help/clion/change-project-root-directory.html)) to set the project root to the root dir of this repo.

### Debugging
To set up debugging in CLion, there are two simple steps required. Firstly, in `CLion -> Settings / Preferences -> Build, Execution, Deploy -> CMake` you will need to add the desired builds (e.g. Debug, Release, RelDebug, etc). There's different ways to configure this, but the easiest is to leave all empty, except the `build path`, which needs to be set to `../build/{build type}`, and CMake Options to which the following flag should be added, with the path to the extension CMakeList:

```
-DDUCKDB_EXTENSION_CONFIGS=<path_to_the_exentension_CMakeLists.txt>
```

The second step is to configure the unittest runner as a run/debug configuration. To do this, go to `Run -> Edit Configurations` and click `+ -> Cmake Application`. The target and executable should be `unittest`. This will run all the DuckDB tests. To specify only running the extension specific tests, add `--test-dir ../../.. [sql]` to the `Program Arguments`. Note that it is recommended to use the `unittest` executable for testing/development within CLion. The actual DuckDB CLI currently does not reliably work as a run target in CLion.
