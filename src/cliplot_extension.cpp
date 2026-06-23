#include "duckdb/common/exception.hpp"
#include "duckdb/common/types.hpp"
#include "duckdb/function/function.hpp"
#include "duckdb/function/table_function.hpp"
#include "incplot-lib.hpp"
#include "incplot-lib/datastore.hpp"
#include "incplot-lib/plot_structures.hpp"
#include <algorithm>
#include <cassert>
#include <typeindex>
#include <variant>
#define DUCKDB_EXTENSION_MAIN

#include "cliplot_extension.hpp"

namespace duckdb {

constexpr const size_t CLIPLOT_DEFAULT_PLOT_WIDTH = 50;
constexpr const size_t CLIPLOT_DEFAULT_PLOT_HEIGHT = 13;

struct CliplotBindData : public TableFunctionData {
    CliplotBindData(idx_t plot_col_idx, const std::string &x_name, const std::string &y_name,
                      idx_t width, idx_t height, std::optional<std::type_index> plot_type,
                      bool x_is_varchar) :
        plot_col_idx(plot_col_idx), x_name(x_name), y_name(y_name), width(width),
        height(height), plot_type(plot_type), x_is_varchar(x_is_varchar) {}

    idx_t plot_col_idx;
    std::string x_name;
    std::string y_name;
    idx_t width;
    idx_t height;
    std::optional<std::type_index> plot_type;
    bool x_is_varchar;
};

struct CliplotLocalState : public LocalTableFunctionState {
    CliplotLocalState() : current_plot_row_idx(0), current_plot_lines_produced(0) {}

    idx_t current_plot_row_idx;
    idx_t current_plot_lines_produced;
};

std::string generate_plot(const incom::terminal_plot::DataStore::varCol_t &xs_vec,
                          const std::vector<double> &ys_vec, const string &x_name, const string &y_name,
                          idx_t width, idx_t height, std::optional<std::type_index> plot_type) {
    idx_t size = ys_vec.size();

    auto dp_ctor = incom::terminal_plot::DesiredPlot::DP_CtorStruct{};
    dp_ctor.tar_width = width;
    dp_ctor.tar_height = height - 1; // 1 extra line required for x axis label
    dp_ctor.plot_type_name = plot_type;

    dp_ctor.lts_colID = 0;
    dp_ctor.v_colIDs = {1};
    dp_ctor.colScheme = incstd::console::color_schemes::defaultScheme16;
    dp_ctor.filter_outsideStdDev = std::nullopt;
    auto dp = incom::terminal_plot::DesiredPlot(dp_ctor);


    auto ds_ctor = incom::terminal_plot::DataStore::DS_CtorObj{};
    ds_ctor.data = {std::make_pair(x_name, xs_vec), std::make_pair(y_name, ys_vec)};
    auto xs_itemFlags = std::vector<unsigned int>(size, 0b0);
    auto ys_itemFlags = std::vector<unsigned int>(size, 0b0);
    ds_ctor.itemFlags = std::vector<std::vector<unsigned int>>{xs_itemFlags, ys_itemFlags};
    auto ds = incom::terminal_plot::DataStore(ds_ctor);

    // Avoiding evaluate_onePSpossibility or evaluate_allPSpossibilities because plots with "category-like"
    // data (that is, less than 50% distinct values) won't work when incplot-lib evaluates them itself.

    dp.filterFlags = ds.compute_filterFlags({0, 1}, std::nullopt);
    if (!dp.valAxesNames_bool.has_value()) { dp.valAxesNames_bool = false; }
    if (!dp.valAxesLabels_bool.has_value()) { dp.valAxesLabels_bool = false; }
    if (!dp.valAutoFormat_bool.has_value()) { dp.valAutoFormat_bool = true; }
    if (!dp.legend_bool.has_value()) { dp.legend_bool = false; }

    auto plotStruct = incom::terminal_plot::build_plotStructure(dp, ds);
    if (!plotStruct.has_value()) {
        throw InvalidInputException("Failed to build plot structure: " + plotStruct.error().message());
    }

    // handle all possible variants that plotStruct could hold
    auto buildString = [&](auto &&ps){
        return ps.build_plotAsString();
    };

    auto plot = std::visit(buildString, plotStruct.value());
    return plot;
}


static unique_ptr<FunctionData> CliplotBind(ClientContext &context, TableFunctionBindInput &input,
                                              vector<LogicalType> &return_types, vector<string> &names) {

    // Find the correct column of the input table to use for the plot
    idx_t plot_col_idx;
    auto plot_col_name = input.named_parameters["col"];
    if (plot_col_name.IsNull()) {
        plot_col_idx = input.input_table_types.size() - 1; // default to last column
    } else {
        auto it = std::find(input.input_table_names.begin(), input.input_table_names.end(), plot_col_name.ToString());
        if (it == input.input_table_names.end()) {
            throw BinderException("unknown column name \"" + plot_col_name.ToString() + "\"");
        }
        plot_col_idx = std::distance(input.input_table_names.begin(), it);
    }

    // Set height and width
    idx_t height = CLIPLOT_DEFAULT_PLOT_HEIGHT;
    auto height_val = input.named_parameters["height"];
    if (!height_val.IsNull()) {
        height = height_val.GetValue<idx_t>();
        if (height < 5 || height > 1000) {
            throw BinderException("plot height must be between 5 and 1000");
        }
    }
    idx_t width = CLIPLOT_DEFAULT_PLOT_WIDTH;
    auto width_val = input.named_parameters["width"];
    if (!width_val.IsNull()) {
        width = width_val.GetValue<idx_t>();
        if (width < 5 || width > 1000) {
            throw BinderException("plot width must be between 5 and 1000");
        }
    }

    // Set plot type
    auto plot_type_val = input.named_parameters["type"];
    std::string plot_type_str = plot_type_val.IsNull()
        ? "barv"
        : plot_type_val.GetValue<std::string>();
    std::type_index plot_type(typeid(incom::terminal_plot::plot_structures::BarV));

    if (plot_type_str == "barhm") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::BarHM));
    } else if (plot_type_str == "barhs") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::BarHS));
    } else if (plot_type_str == "barv" || plot_type_str == "bar") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::BarV));
    } else if (plot_type_str == "barvm") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::BarVM));
    } else if (plot_type_str == "line" || plot_type_str == "multiline") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::Multiline));
    } else if (plot_type_str == "scatter") {
        plot_type = std::type_index(typeid(incom::terminal_plot::plot_structures::Scatter));
    } else {
        throw BinderException("unknown plot type \"" + plot_type_str + "\"");
    }

    // Validate input column with list of structs of numbers
    idx_t col_count = input.input_table_types.size();
    if (col_count < 1) {
        throw BinderException("plot() requires at least one argument");
    }
    if (input.input_table_types[plot_col_idx].id() != LogicalTypeId::LIST) {
        throw BinderException("plot() requires a *list* of struct of two values, either both numbers, or a text and a number, as column to plot");
    }
    auto list_subtype = ListType::GetChildType(input.input_table_types[plot_col_idx]);
    if (list_subtype.id() != LogicalTypeId::STRUCT) {
        throw BinderException("plot() requires a list of *struct* of two values, either both numbers, or a text and a number, as column to plot");
    }
    if (StructType::GetChildCount(list_subtype) != 2) {
        throw BinderException("plot() requires a list of struct of *two values*, either both numbers, or a text and a number, as column to plot");
    }
    auto struct_subtype_1 = StructType::GetChildType(list_subtype, 0);
    auto struct_subtype_2 = StructType::GetChildType(list_subtype, 1);
    bool x_is_varchar = struct_subtype_1.id() == LogicalTypeId::VARCHAR;
    if ((!struct_subtype_1.IsNumeric() && !x_is_varchar) || !struct_subtype_2.IsNumeric()) {
        throw BinderException("plot() requires a list of struct of two values, *either both numbers, or a text and a number*, as column to plot");
    }
    if (x_is_varchar && (plot_type_str == "line" || plot_type_str == "scatter")) {
        throw BinderException("plot types \"line\" and \"scatter\" only work with numeric x values. Try using a \"bar*\" plot, or change the x values to numeric.");
    }

    // Determine axis labels
    std::string x_name, y_name;
    if(StructType::IsUnnamed(list_subtype)) {
        x_name = "x";
        y_name = "y";
    } else {
        x_name = StructType::GetChildName(list_subtype, 0);
        y_name = StructType::GetChildName(list_subtype, 1);
    }

    // Set output column types and names
    for (idx_t i = 0; i < col_count; i++) {
        if (i != plot_col_idx) {
            return_types.push_back(input.input_table_types[i]);
        } else {
            return_types.push_back(LogicalType::VARCHAR);
        }
        names.emplace_back(input.input_table_names[i]);
    }

    return make_uniq<CliplotBindData>(plot_col_idx, x_name, y_name, width, height, plot_type, x_is_varchar);
}

static unique_ptr<LocalTableFunctionState> CliplotLocalInit(ExecutionContext &context, TableFunctionInitInput &input, GlobalTableFunctionState *global_state) {
    return make_uniq<CliplotLocalState>();
}


static OperatorResultType CliplotFunction(ExecutionContext &context, TableFunctionInput &data_p, DataChunk &input,
                                            DataChunk &output) {
    auto &bind_data = data_p.bind_data->Cast<CliplotBindData>();
    auto &local_state = data_p.local_state->Cast<CliplotLocalState>();
    idx_t outputCapacity = output.GetCapacity();

    idx_t col_count = input.ColumnCount();
    idx_t row_count = input.size();

    std::vector<std::tuple<std::string, idx_t>> plot_output{};
    idx_t output_count = 0;

    bool have_more_output = false;
    idx_t skip_first_plot_lines = local_state.current_plot_lines_produced;

    for (idx_t row_idx = local_state.current_plot_row_idx; row_idx < row_count; row_idx++) {
        auto xs_ys_tupe_list = input.GetValue(bind_data.plot_col_idx, row_idx);
        auto xs_ys_tuples = ListValue::GetChildren(xs_ys_tupe_list);

        std::vector<std::string> xs_varchars{};
        std::vector<double> xs_numbers{};
        std::vector<double> ys{};
        for (idx_t tuple_idx = 0; tuple_idx < xs_ys_tuples.size(); tuple_idx++) {
            auto xs_ys = StructValue::GetChildren(xs_ys_tuples[tuple_idx]);
            if (bind_data.x_is_varchar) {
                xs_varchars.push_back(xs_ys[0].GetValue<std::string>());
            } else {
                xs_numbers.push_back(xs_ys[0].GetValue<double>());
            }
            ys.push_back(xs_ys[1].GetValue<double>());
        }

        incom::terminal_plot::DataStore::varCol_t xs;
        if (bind_data.x_is_varchar) {
            xs = std::move(xs_varchars);
        } else {
            xs = std::move(xs_numbers);
        }

        std::string plot = generate_plot(xs, ys, bind_data.x_name, bind_data.y_name, bind_data.width, bind_data.height, bind_data.plot_type);
        std::istringstream plotstream(plot);
        idx_t current_plot_lines = 0;

        std::string line;
        while (std::getline(plotstream, line)) {
            if (skip_first_plot_lines > 0) { // first n lines of first plot already in previous output chunk
                skip_first_plot_lines--;
            } else if (output_count < outputCapacity) { // we have space, write to output
                plot_output.emplace_back(line, row_idx);
                output_count++;
                current_plot_lines++;
            } else {
                local_state.current_plot_row_idx = row_idx;
                local_state.current_plot_lines_produced = current_plot_lines;
                have_more_output = true;
                break;
            }
        }

        if (have_more_output) {  // We are already full
            break;
        }
    }

    output.SetCardinality(output_count);

    idx_t output_row_idx = 0;
    for (auto& [line, row_idx] : plot_output) {
        for (idx_t col_idx = 0; col_idx < col_count; col_idx++) {
            if (col_idx != bind_data.plot_col_idx) {
                output.SetValue(col_idx, output_row_idx, input.GetValue(col_idx, row_idx));
            } else {
                output.SetValue(col_idx, output_row_idx, Value(line));
            }
        }
        output_row_idx++;
    }


    if (have_more_output) {
        return OperatorResultType::HAVE_MORE_OUTPUT;
    } else {
        local_state.current_plot_row_idx = 0;
        local_state.current_plot_lines_produced = 0;
        return OperatorResultType::NEED_MORE_INPUT;
    }
}


TableFunction GetCliplotFunction() {
    TableFunction fn("plot", {LogicalType::TABLE}, nullptr, CliplotBind, nullptr, CliplotLocalInit);
    fn.in_out_function = CliplotFunction;
    fn.named_parameters["col"] = LogicalType::VARCHAR;
    fn.named_parameters["height"] = LogicalType::UINTEGER;
    fn.named_parameters["width"] = LogicalType::UINTEGER;
    fn.named_parameters["type"] = LogicalType::VARCHAR;
    return fn;
}

static void LoadInternal(ExtensionLoader &loader) {
    loader.RegisterFunction(GetCliplotFunction());
}

void CliplotExtension::Load(ExtensionLoader &loader) {
	LoadInternal(loader);
}
std::string CliplotExtension::Name() {
	return "cliplot";
}

std::string CliplotExtension::Version() const {
#ifdef EXT_VERSION_CLIPLOT
	return EXT_VERSION_CLIPLOT;
#else
	return "";
#endif
}

} // namespace duckdb

extern "C" {

DUCKDB_CPP_EXTENSION_ENTRY(cliplot, loader) {
	duckdb::LoadInternal(loader);
}
}
