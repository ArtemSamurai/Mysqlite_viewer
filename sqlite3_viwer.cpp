#include <iostream>
#include <vector>
#include <windows.h>
#include <d3d11.h>
#include "sqlite3.h"
#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include "misc/cpp/imgui_stdlib.h"
using namespace std;
using namespace ImGui;
// Данные DirectX 11
bool is_op = false;
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;

// Объявления функций
vector<string> table_names();
vector<string> get_column_name(string table_names);
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void TextCenteredInColumn(const char* text) {
    const float avail = ImGui::GetContentRegionAvail().x;
    const float text_w = ImGui::CalcTextSize(text).x;
    if (avail > text_w) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - text_w) * 0.5f);
    }
    ImGui::TextUnformatted(text);
}
static std::string escape_ident(const std::string& ident) {
    std::string out;
    out.reserve(ident.size());
    for (char c : ident) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    return out;
}
void create_w(std::string& c_n, std::vector<std::string>& data) {
    if (data.empty()) {
        if (ImGui::Begin("Nothing", &is_op)) { ImGui::TextUnformatted("Nothing"); }
        ImGui::End();
        return;
    }
    const ImGuiTableFlags tflags =
        ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_BordersOuter |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_ScrollY;

    ImGui::SetNextWindowSize(ImVec2(360, 400), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(c_n.c_str(), &is_op)) {

        if (ImGui::BeginTable("##data_table", 1, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
            ImGui::TableSetupColumn(c_n.c_str());
            ImGui::TableHeadersRow();
            
            ImGui::TableNextRow();
            for(auto item : data) {
                ImGui::TableSetColumnIndex(0);
                TextCenteredInColumn(item.c_str());
                ImGui::Separator();
            }

            ImGui::EndTable();
        } // 22.12.26 - по сути сделал но хочется сделать чтобы оно вертикально выводилось(сделал за 20.12.26)
    }
    ImGui::End();
}
class Database {
    private:
        sqlite3* dcb = nullptr;
    public:
        Database() = default;
        ~Database() { db_close(); }
        Database(const Database&) = delete;
        Database& operator=(const Database&) = delete;
        void db_close() {
            if(dcb != nullptr) {
                sqlite3_close(dcb);
                dcb = nullptr;
            }
        }
        bool is_open() const { return dcb != nullptr; }
        void sqlite_create_db(const char* db_name) {
            std::cout << db_name << '\n';
            if(!db_name || db_name[0] == '\0') { return; }
            db_close();
            int rc = sqlite3_open(db_name, &dcb);
                
            if (rc != SQLITE_OK) {
                std::cerr << "Ошибка подключения к БД: " << sqlite3_errmsg(dcb) << std::endl;
                db_close();
            }
        }
        vector<string> db_execute(const string& sql) { // 05.10.26 - Подключил sqlite3 к проекту для создания своего sqlite3 viewer'а
            if(!dcb) { return {}; }
            sqlite3_stmt* stmt = nullptr;
            string result = "";
            vector<string> res = {};
            if (sqlite3_prepare_v2(dcb, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                // Если строка найдена (в вашем случае вернется 23)
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    
                    const unsigned char* rawText = sqlite3_column_text(stmt, 0);
                    if(rawText != nullptr) {
                        result = reinterpret_cast<const char*>(rawText);
                        res.push_back(result);
                    }
                }
            } else {
                return {sqlite3_errmsg(dcb)};
            }
            
            sqlite3_finalize(stmt);
            return res;
        }
        void send_execute(bool& is_open) {
            ImGuiTableFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiInputTextFlags_ReadOnly;
            ImGuiInputTextFlags flags_inp = ImGuiInputTextFlags_None | ImGuiInputTextFlags_EnterReturnsTrue;
            if(!is_open) return;
            static string execute_to_db = "";
            static string res = "";
            static char result_buf[512] = "";
            static std::string sql_query = "";
            static std::string preview_sql_query = "";
            static std::vector<std::string> items = { "SELECT", "INSERT", "UPDATE", "DELETE", "ELSE" };
            static int current_idx = 0;
            static float query_box_h = 80.0f;
            float box_w = ImGui::GetContentRegionAvail().x;
            if(ImGui::Begin("Запрос в базу", &is_open)) {
                const char* combo_preview_value = items[current_idx].c_str();
            
                if (ImGui::BeginCombo("Выберите тип запроса", combo_preview_value))
                {
                    for (int n = 0; n < items.size(); n++)
                    {
                        const bool is_selected = (current_idx == n);
                        if (ImGui::Selectable(items[n].c_str(), is_selected))
                        {
                            current_idx = n;
                        }
                        if (is_selected)
                    
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                ImGui::InputTextMultiline("Запрос(Без спец слова)", &sql_query, ImVec2(box_w, query_box_h), flags_inp); // 22.11.26 - Сделать функцию которая как раз и будет обрабатывать запрос
                preview_sql_query = (items[current_idx] == "ELSE" ?  "" : items[current_idx] + " ") + sql_query;
                ImGui::InputTextMultiline("##Как выглядит запрос", &preview_sql_query, ImVec2(box_w, query_box_h), flags);
                if(Button("Отправить", ImVec2(100, 20))) {
                    execute_to_db = (items[current_idx] == "ELSE" ? "" : items[current_idx]) + " " + string(sql_query); // 06.12.26 - разобраться почему не отпрвляется запрос от гемини PRAGMA foreign_keys = ON;
                    vector<string> out = db_execute(execute_to_db);
                    for(auto i : out) res += i + " ";
                    snprintf(result_buf, sizeof(result_buf), "%s", res.c_str()); // 14.12.26 - Сделал вывод ВСЕХ найденых элементов, а не только первого попавшегося
                    res = "";
                }
                ImGui::InputText("Результат", result_buf, IM_ARRAYSIZE(result_buf), flags);
            }
            ImGui::End();
        }
        int db_size() {
            sqlite3_stmt* stmt = nullptr;
                
            const char* exec = "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%';";
                
            if(sqlite3_prepare_v2(dcb, exec, -1, &stmt, nullptr) == SQLITE_OK) {
                if(sqlite3_step(stmt) == SQLITE_ROW) {
                    int ret = sqlite3_column_int(stmt, 0);
                    sqlite3_finalize(stmt);
                    return ret;
                }
                sqlite3_finalize(stmt);
            }
            return 0;
        }
        vector<string> table_names() {
            vector<string> table_name;
                
            sqlite3_stmt* stmt = nullptr;
                
            const char* exec = "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%';";
                
            if(sqlite3_prepare_v2(dcb, exec, -1, &stmt, nullptr) == SQLITE_OK) {
                while(sqlite3_step(stmt) == SQLITE_ROW) {
                    const unsigned char* text = sqlite3_column_text(stmt, 0);
                    if(text != nullptr) {
                        table_name.push_back(reinterpret_cast<const char*>(text));
                    }
                }
                sqlite3_finalize(stmt);
                return table_name;
            }
            return {};
        } // Сделать создание таблиц 09.10.26
        vector<string> get_column_name(string table_names) {
            std::vector<std::string> column_names;
            sqlite3_stmt* stmt = nullptr;
            std::string query = "PRAGMA table_info(\"" + escape_ident(table_names) + "\");";
            if(!table_names.empty() && db_size() > 0) {
                if (sqlite3_prepare_v2(dcb, query.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                
                    // Цикл идет по каждой колонке таблицы сверху вниз
                    while (sqlite3_step(stmt) == SQLITE_ROW) {
                        // В результате PRAGMA table_info:
                        // индекс 1 — это всегда имя колонки (текст)
                        const unsigned char* col_name = sqlite3_column_text(stmt, 1);
                        if (col_name != nullptr) {
                            // Превращаем в std::string и сохраняем в наш вектор
                            column_names.push_back(reinterpret_cast<const char*>(col_name));
                        }
                    }
                }
                else {
                    std::cerr << "Ошибка при получении колонок: " << sqlite3_errmsg(dcb) << std::endl;
                }
                // Освобождаем память стейтмента
                sqlite3_finalize(stmt);
            }
            return column_names;
        }
        void db_output(ImGuiTableFlags flags, const std::vector<std::string>& table_names) {
            if (table_names.empty()) {
                return;
            }
        
            // 1. Собираем данные для всех колонок заранее, чтобы знать их размеры
            std::vector<std::vector<std::string>> all_columns_data;
                static vector<string> t_n = {};
                static vector<string> data = {};
                static string selectable_name = "";
                size_t max_rows = 0;
            
                for (const auto& table : table_names) {
                    std::vector<std::string> column = get_column_name(table);
                    if (column.size() > max_rows) {
                        max_rows = column.size();
                    }
                    all_columns_data.push_back(std::move(column));
                }
            
                // 2. Инициализируем таблицу в ImGui. 
                // Количество колонок строго равно размеру table_names.size()
                if (ImGui::BeginTable("db_output", static_cast<int>(table_names.size()), flags)) {
                    
                    // Настраиваем заголовки (названия таблиц)
                    for (const auto& table : table_names) {
                        ImGui::TableSetupColumn(table.c_str());
                    }
                    ImGui::TableHeadersRow();
                
                    // 3. Главный цикл по строкам (сверху вниз)
                    for (size_t row = 0; row < max_rows; ++row) {
                        ImGui::TableNextRow();
                    
                        for (size_t col = 0; col < all_columns_data.size(); ++col) {
                            ImGui::TableSetColumnIndex(static_cast<int>(col));
                        
                            if (row < all_columns_data[col].size()) {
                                const std::string& cell_text = all_columns_data[col][row];
                            
                                ImGui::PushID(static_cast<int>(row * all_columns_data.size() + col));
                                if (ImGui::Selectable(cell_text.c_str(), false)) {
                                    std::string sql = "SELECT \"" + escape_ident(all_columns_data[col][row]) +
                              "\" FROM \"" + escape_ident(table_names[col]) + "\";";
                                    selectable_name = all_columns_data[col][row];
                                    data = db_execute(sql);
                                    is_op = !is_op;
                                } // 12.12.26 - Сделать возможнсть выбирать и смотреть что внутри колонки
                                ImGui::PopID();
                            } else {
                                ImGui::TextUnformatted("");
                            }
                        }
                    }
                    if(is_op) create_w(selectable_name, data);
                    ImGui::EndTable();
                } // Да, не без помощи иишки но сделал 26.10.26 - предложено. 29.10.26 - сделано
        }
};

int main(int, char**)
{   
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    // 1. Создание окна Win32
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"ImGui DX11 Class", nullptr };
    ::RegisterClassExW(&wc);
    HWND hwnd = ::CreateWindowW(wc.lpszClassName, L"Dear ImGui DirectX11 Window", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, 300, 100, 1280, 720, nullptr, nullptr, wc.hInstance, nullptr);

    // 2. Инициализация DirectX 11
    if (!CreateDeviceD3D(hwnd))
    {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    // 3. Настройка контекста Dear ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGuiStyle& style = ImGui::GetStyle();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Включить управление клавиатурой
    ImFont* font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", 16.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());

    // Стиль оформления
    style.WindowRounding = 6.0f;
    style.FrameRounding = 6.0f;
    ImGui::StyleColorsDark();

    // 4. Инициализация бэкендов для Win32 и DirectX 11
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Состояние основного окна
    ImVec4 clear_color = ImVec4(0.45f, 0.55f, 0.60f, 1.00f);

    // 5. Главный цикл приложения
    Database data;
    bool done = false;
    while (!done)
    {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        // static ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove;
        // Старт нового кадра ImGui
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        // --- ВАШ GUI КОД ЗДЕСЬ ---
        {
            static char message[128] = "";
            static vector<string> table_name = {};
            static vector<string> column_names = {};
            Begin("Просмотр базы данных", nullptr);
                // Определяем флаги (например, отображение сетки и чередующийся цвет строк)
            ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
            if(data.is_open()) {
                table_name = data.table_names();
                
                if(Button("Сбросить указатель на бд", ImVec2(220, 20))){
                    data.db_close();
                } // SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'; сделать так же но с этой командой 07.10.26. 09.10.26 - Сделано! 
                ImGui::SameLine();
                // Объявляем переменную для хранения состояния чекбокса
                static bool myCheckboxState = false; 
                
                // Отрисовка чекбокса
                if (ImGui::Checkbox("Запросы в бд", &myCheckboxState));
                data.send_execute(myCheckboxState);
                // 13.10.26 разобраться почему не выводяться значения 17.10.26 - Разобрался
                data.db_output(flags, table_name);
            }
            if(!data.is_open()) {
                if (ImGui::InputText("Открыть/создать бд", message, IM_ARRAYSIZE(message), ImGuiInputTextFlags_EnterReturnsTrue))
                {
                    // Этот блок выполнится ТОЛЬКО при нажатии на Enter
                    data.sqlite_create_db(message);
                    
                    // Опционально: очищаем буфер после отправки, чтобы поле снова стало пустым
                    message[0] = '\0';
                }
            }
            ImGui::End();
            //if(show_demo) { ShowDemoWindow(); }
        }

        // Рендеринг ImGui
        ImGui::Render();
        const float clear_color_with_alpha[4] = { clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        // Вывод на экран (Vertical Sync включен: 1)
        g_pSwapChain->Present(1, 0);
    }

    // Очистка ресурсов
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}

// Вспомогательные функции DirectX 11
bool CreateDeviceD3D(HWND hWnd)
{
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget()
{
    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget()
{
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

// Передача событий ввода Win32 в ImGui
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED)
        {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Отключаем Alt для меню
            return 0;
        break;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}