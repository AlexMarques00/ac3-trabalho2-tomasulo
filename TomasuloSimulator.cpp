#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <map>
#include <fstream> 
#include <limits> // Necessário para std::numeric_limits para manipulação do buffer

using namespace std;

// --- Configurações da Arquitetura ---
const int N_ADD_RS = 3; // Número de Estações de Reserva para ADD/SUB (RS)
const int N_MUL_RS = 2; // Número de Estações de Reserva para MUL/DIV (RS)
const int LATENCY_ADD = 2; // Latência de execução para ADD/SUB
const int LATENCY_MUL = 10; // Latência de execução para MUL
const int LATENCY_DIV = 40; // Latência de execução para DIV

// --- Estrutura de Dados da Instrução ---
struct Instruction {
    string op;
    string dest;
    string src1;
    string src2;
    int issue = -1;
    int start_exec = -1;
    int write_result = -1;
    int completion = -1;
};

// --- Estrutura da Estação de Reserva (RS) ---
struct ReservationStation {
    string name;       // Nome da estação (Ex: Add1, Mul2)
    bool busy = false; // Ocupada?
    string op;         // Operação (ADD, SUB, MUL, DIV)
    double vj = 0.0;   // Valor do operando J
    double vk = 0.0;   // Valor do operando K
    string qj = "";    // Nome da RS que irá produzir J
    string qk = "";    // Nome da RS que irá produzir K
    string dest = "";  // Registrador de Destino (Ex: F6)
    int time_to_exec = 0; // Contagem regressiva para a execução (em ciclos)
    int instruction_index = -1; // Índice da instrução na fila original
    
    // Reseta o estado da RS para livre
    void reset() {
        busy = false;
        op = "";
        vj = vk = 0.0;
        qj = qk = "";
        dest = "";
        time_to_exec = 0;
        instruction_index = -1;
    }
};

// --- Estado do Registrador (Register Status) ---
struct RegisterStatus {
    double value = 0.0; // Valor atual do registrador (Arquivo de Registradores)
    string qi = "";     // Nome da RS que irá produzir o valor (Empty se disponível)
};

// Variáveis Globais do Estado
vector<Instruction> instruction_queue;
vector<ReservationStation> add_rs;
vector<ReservationStation> mul_rs;
map<string, RegisterStatus> reg_status;

// --- Funções de Inicialização e Helper ---

// Inicializa as Estações de Reserva e o Status dos Registradores
void initialize_tomasulo() {
    // Inicializa Estações de Reserva para ADD/SUB
    for (int i = 0; i < N_ADD_RS; ++i) {
        ReservationStation rs;
        rs.name = "Add" + to_string(i + 1);
        add_rs.push_back(rs);
    }
    // Inicializa Estações de Reserva para MUL/DIV
    for (int i = 0; i < N_MUL_RS; ++i) {
        ReservationStation rs;
        rs.name = "Mul" + to_string(i + 1);
        mul_rs.push_back(rs);
    }

    // Inicializa o Status dos Registradores F0, F2, F4, ..., F30 (32 regs)
    for (int i = 0; i <= 30; i += 2) {
        string reg_name = "F" + to_string(i);
        // Valores iniciais para simulação (ex: F0=1.0, F2=2.0, ...)
        reg_status[reg_name].value = (double)(i / 2 + 1); 
        reg_status[reg_name].qi = "";
    }
}

// Lê as instruções de um arquivo
bool load_instructions(const string& filename) {
    ifstream file(filename);
    if (!file.is_open()) {
        cerr << "Erro: Nao foi possivel abrir o arquivo de instrucoes: " << filename << endl;
        return false;
    }

    string line;
    while (getline(file, line)) {
        stringstream ss(line);
        string segment;
        vector<string> segments;
        // As instruções são esperadas no formato OP DEST, SRC1, SRC2 (separadas por vírgula e espaço)
        // Ex: ADD.D F6, F4, F2
        
        while (getline(ss, segment, ',')) {
            // Remove espaços em branco
            segment.erase(0, segment.find_first_not_of(" \t\r\n"));
            segment.erase(segment.find_last_not_of(" \t\r\n") + 1);
            segments.push_back(segment);
        }

        if (segments.size() == 3) {
            stringstream s_op(segments[0]);
            string op_code;
            string dest_reg;

            // Divide a primeira string (OP DEST) em OP e DEST
            s_op >> op_code >> dest_reg;
            
            Instruction instr;
            instr.op = op_code;
            instr.dest = dest_reg;
            instr.src1 = segments[1];
            instr.src2 = segments[2];
            instruction_queue.push_back(instr);
        } else if (segments.size() > 0) {
            cerr << "Aviso: Linha de instrucao ignorada devido a formato incorreto: " << line << endl;
        }
    }
    file.close();
    return true;
}

// Busca uma Estação de Reserva livre no vetor fornecido
ReservationStation* find_free_rs(vector<ReservationStation>& rs_set) {
    for (size_t i = 0; i < rs_set.size(); ++i) {
        if (!rs_set[i].busy) {
            return &rs_set[i];
        }
    }
    return nullptr;
}

// Retorna o ponteiro para a RS pelo nome
ReservationStation* get_rs_by_name(const string& name) {
    for (auto& rs : add_rs) {
        if (rs.name == name) return &rs;
    }
    for (auto& rs : mul_rs) {
        if (rs.name == name) return &rs;
        
    }
    return nullptr;
}

// --- Funções de Impressão do Estado ---

void print_separator() {
    cout << "\n----------------------------------------------------------------------------------------------------------------------------------------\n";
}

// Exibe o estado da Fila de Instruções
void print_instruction_queue() {
    cout << "Fila de Instrucoes:\n";
    cout << setw(5) << "Instr" << " | " << setw(10) << "OP" << " | " << setw(5) << "DEST" << " | " << setw(5) << "SRC1" << " | " << setw(5) << "SRC2" << " | " 
         << setw(8) << "Issue" << " | " << setw(10) << "Start Exec" << " | " << setw(12) << "Write Result" << " | " << setw(10) << "Completion" << endl;
    cout << "------------------------------------------------------------------------------------------------\n";
    
    for (size_t i = 0; i < instruction_queue.size(); ++i) {
        const auto& instr = instruction_queue[i];
        cout << setw(5) << i + 1 << " | " << setw(10) << instr.op << " | " << setw(5) << instr.dest << " | " << setw(5) << instr.src1 << " | " << setw(5) << instr.src2 << " | "
             << setw(8) << (instr.issue != -1 ? to_string(instr.issue) : "-") << " | "
             << setw(10) << (instr.start_exec != -1 ? to_string(instr.start_exec) : "-") << " | "
             << setw(12) << (instr.write_result != -1 ? to_string(instr.write_result) : "-") << " | "
             << setw(10) << (instr.completion != -1 ? to_string(instr.completion) : "-") << endl;
    }
}

// Exibe o estado das Estações de Reserva
void print_reservation_stations() {
    cout << "\nEstacoes de Reserva (Reservation Stations - RS):\n";
    cout << setw(5) << "Nome" << " | " << setw(5) << "Busy" << " | " << setw(5) << "Op" << " | " << setw(8) << "Vj" << " | " << setw(8) << "Vk" << " | " 
         << setw(5) << "Qj" << " | " << setw(5) << "Qk" << " | " << setw(5) << "Dest" << " | " << setw(12) << "Time to Exec" << endl;
    cout << "-----------------------------------------------------------------------------\n";

    auto print_rs_set = [](const vector<ReservationStation>& rs_set) {
        for (const auto& rs : rs_set) {
            cout << setw(5) << rs.name << " | " << setw(5) << (rs.busy ? "Sim" : "Nao") << " | " 
                 << setw(5) << rs.op << " | " 
                 << setw(8) << (rs.qj.empty() && rs.busy ? to_string(rs.vj) : "-") << " | "
                 << setw(8) << (rs.qk.empty() && rs.busy ? to_string(rs.vk) : "-") << " | "
                 << setw(5) << rs.qj << " | "
                 << setw(5) << rs.qk << " | "
                 << setw(5) << rs.dest << " | "
                 << setw(12) << (rs.busy && rs.time_to_exec > 0 ? to_string(rs.time_to_exec) : "-") << endl;
        }
    };

    print_rs_set(add_rs);
    print_rs_set(mul_rs);
}

// Exibe o estado dos Registradores (Register Status e Valores)
void print_register_status() {
    cout << "\nStatus dos Registradores (Register Status) e Arquivo:\n";
    cout << setw(5) << "Reg" << " | " << setw(15) << "Valor (RF)" << " | " << setw(5) << "Qi" << endl;
    cout << "----------------------------\n";
    for (int i = 0; i <= 30; i += 2) {
        string reg_name = "F" + to_string(i);
        const auto& status = reg_status[reg_name];
        cout << setw(5) << reg_name << " | " << fixed << setprecision(8) << setw(15) << status.value << " | " << setw(5) << status.qi << endl;
    }
}

// --- Funções do Algoritmo de Tomasulo (Ciclo a Ciclo) ---

// Estágio 1: Issue (Despacho)
void issue_stage(int current_cycle, int& next_instruction_to_issue) {
    if (next_instruction_to_issue < instruction_queue.size()) {
        Instruction& instr = instruction_queue[next_instruction_to_issue];
        ReservationStation* rs = nullptr;
        vector<ReservationStation>* rs_set = nullptr;
        int latency = 0;

        // 1. Escolhe o conjunto de RS
        if (instr.op == "ADD.D" || instr.op == "SUB.D") {
            rs_set = &add_rs;
            latency = LATENCY_ADD;
        } else if (instr.op == "MUL.D") {
            rs_set = &mul_rs;
            latency = LATENCY_MUL;
        } else if (instr.op == "DIV.D") {
            rs_set = &mul_rs;
            latency = LATENCY_DIV;
        }

        if (rs_set) {
            // 2. Tenta encontrar RS livre
            rs = find_free_rs(*rs_set);
            
            if (rs) {
                // 3. Issue OK
                instr.issue = current_cycle;
                rs->busy = true;
                rs->op = instr.op;
                rs->dest = instr.dest;
                rs->time_to_exec = latency;
                rs->instruction_index = next_instruction_to_issue;

                // 4. Verifica dependências (Fonte 1)
                const string& src1 = instr.src1;
                if (reg_status.count(src1) && !reg_status[src1].qi.empty()) {
                    // Dependência RAW: Operando J é esperado da RS (Qi)
                    rs->qj = reg_status[src1].qi;
                    rs->vj = 0.0; // Valor não importa, Qj está setado
                } else if (reg_status.count(src1)) {
                    // Operando J disponível
                    rs->qj = "";
                    rs->vj = reg_status[src1].value;
                }

                // 5. Verifica dependências (Fonte 2)
                const string& src2 = instr.src2;
                if (reg_status.count(src2) && !reg_status[src2].qi.empty()) {
                    // Dependência RAW: Operando K é esperado da RS (Qi)
                    rs->qk = reg_status[src2].qi;
                    rs->vk = 0.0; // Valor não importa, Qk está setado
                } else if (reg_status.count(src2)) {
                    // Operando K disponível
                    rs->qk = "";
                    rs->vk = reg_status[src2].value;
                }

                // 6. Atualiza o Status do Registrador de Destino (Qi)
                reg_status[instr.dest].qi = rs->name;
                
                next_instruction_to_issue++; // Avança para a próxima instrução
                
                cout << "[Issue] Instrucao " << next_instruction_to_issue << " (" << instr.op << " " << instr.dest << ") despachada para " << rs->name << endl;
            } else {
                // RS ocupada
                cout << "[Issue] Falha ao despachar instrucao " << next_instruction_to_issue + 1 << " (" << instr.op << "). RS ocupada." << endl;
            }
        }
    }
}

// Estágio 2: Execute (Execução) - Inclui o Write Result (CDB) para o resultado do ciclo anterior
void execute_and_cdb_stage(int current_cycle, double& cdb_value, string& cdb_rs_name, string& cdb_dest_reg) {
    
    // Reseta o estado do CDB (Barramento Comum de Dados) para este ciclo
    cdb_value = 0.0;
    cdb_rs_name = "";
    cdb_dest_reg = "";
    
    // Lista de ponteiros para as RS que concluíram a execução neste ciclo
    vector<ReservationStation*> finished_rs;

    // Função auxiliar para processar um conjunto de RS
    auto process_rs_set = [&](vector<ReservationStation>& rs_set) {
        for (auto& rs : rs_set) {
            if (rs.busy) {
                // 1. Verifica se os operandos estão prontos (Qj e Qk vazios)
                if (rs.qj.empty() && rs.qk.empty()) {
                    // Se a execução ainda não começou, marca o início
                    if (instruction_queue[rs.instruction_index].start_exec == -1) {
                        instruction_queue[rs.instruction_index].start_exec = current_cycle;
                        cout << "[Exec] Instrucao " << rs.instruction_index + 1 << " (" << rs.op << ") comeca a executar em " << rs.name << endl;
                    }
                    
                    // 2. Decrementa o tempo restante
                    rs.time_to_exec--;

                    // 3. Verifica se a execução terminou
                    if (rs.time_to_exec == 0) {
                        finished_rs.push_back(&rs);
                    }
                }
            }
        }
    };
    
    // Processa ADD/SUB e MUL/DIV
    process_rs_set(add_rs);
    process_rs_set(mul_rs);
    
    // 4. Write Result (CDB)
    if (!finished_rs.empty()) {
        // Assume-se que apenas uma instrução pode escrever no CDB por ciclo (Single CDB)
        ReservationStation* finished_rs_ptr = finished_rs[0]; 
        
        // Calcula o resultado (Simulação de execução)
        double result = 0.0;
        if (finished_rs_ptr->op == "ADD.D") result = finished_rs_ptr->vj + finished_rs_ptr->vk;
        else if (finished_rs_ptr->op == "SUB.D") result = finished_rs_ptr->vj - finished_rs_ptr->vk;
        else if (finished_rs_ptr->op == "MUL.D") result = finished_rs_ptr->vj * finished_rs_ptr->vk;
        else if (finished_rs_ptr->op == "DIV.D") result = finished_rs_ptr->vj / finished_rs_ptr->vk;
        
        // Coloca o resultado no CDB
        cdb_value = result;
        cdb_rs_name = finished_rs_ptr->name;
        cdb_dest_reg = finished_rs_ptr->dest;
        
        instruction_queue[finished_rs_ptr->instruction_index].write_result = current_cycle;

        cout << "[CDB] Instrucao " << finished_rs_ptr->instruction_index + 1 << " (" << finished_rs_ptr->op << ") escreve resultado (" << result << ") no CDB em " << cdb_rs_name << endl;
        
        // Reseta a RS após a escrita no CDB (Write Result)
        finished_rs_ptr->reset();
    }
}

// Estágio 3: Update (Atualização)
void update_stage(int current_cycle, double cdb_value, const string& cdb_rs_name, const string& cdb_dest_reg) {
    if (!cdb_rs_name.empty()) {
        // 1. Atualiza Status dos Registradores (Qi) e o Arquivo de Registradores (RF)
        if (reg_status.count(cdb_dest_reg) && reg_status[cdb_dest_reg].qi == cdb_rs_name) {
            reg_status[cdb_dest_reg].value = cdb_value; // Atualiza o valor no RF
            reg_status[cdb_dest_reg].qi = "";           // Limpa o Qi
            
            // Marca a conclusão na Fila de Instruções
            // Nota: No Tomasulo, Completion é o mesmo ciclo que Write Result, ou o ciclo seguinte.
            // Para simplificar, usamos o ciclo Write Result como Completion.
            for (auto& instr : instruction_queue) {
                if (instr.dest == cdb_dest_reg && instr.write_result == current_cycle) {
                    instr.completion = current_cycle;
                }
            }
        }

        // 2. Atualiza Estações de Reserva em espera
        auto update_rs_set = [&](vector<ReservationStation>& rs_set) {
            for (auto& rs : rs_set) {
                if (rs.busy) {
                    // Verifica se o operando J estava esperando pelo resultado do CDB
                    if (rs.qj == cdb_rs_name) {
                        rs.vj = cdb_value;
                        rs.qj = ""; // Libera a dependência
                        cout << "[Update] RS " << rs.name << " recebe Vj (" << cdb_value << ") do CDB (via " << cdb_rs_name << ")." << endl;
                    }
                    // Verifica se o operando K estava esperando pelo resultado do CDB
                    if (rs.qk == cdb_rs_name) {
                        rs.vk = cdb_value;
                        rs.qk = ""; // Libera a dependência
                        cout << "[Update] RS " << rs.name << " recebe Vk (" << cdb_value << ") do CDB (via " << cdb_rs_name << ")." << endl;
                    }
                }
            }
        };

        update_rs_set(add_rs);
        update_rs_set(mul_rs);
    }
}

// --- Função Principal de Simulação ---

void run_simulation() {
    int current_cycle = 1;
    int next_instruction_to_issue = 0;
    int completed_instructions = 0;
    const int total_instructions = instruction_queue.size();

    // Variaveis de estado do CDB
    double cdb_value = 0.0;
    string cdb_rs_name = "";
    string cdb_dest_reg = "";
    
    // --- NOVO: Controle de visualização ciclo a ciclo ---
    cout << "Deseja visualizar a simulacao ciclo a ciclo? (S/N): ";
    string input_mode;
    // Garante que o buffer de entrada esteja limpo antes de ler o modo
    cin.clear();
    cin >> input_mode; 
    bool cycle_by_cycle = (input_mode == "S" || input_mode == "s");
    
    if (cycle_by_cycle) {
        // Consome o caractere de nova linha pendente (do cin >> input_mode)
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
    }
    // --- Fim do Controle de visualização ---

    cout << "### INICIO DA SIMULACAO DO ALGORITMO DE TOMASULO ###\n";
    
    // Loop principal de simulação
    while (completed_instructions < total_instructions) {
        
        print_separator();
        cout << "--- CICLO " << current_cycle << " ---\n";

        // Estágios para o ciclo atual: Write Result (do ciclo anterior), Execute, Issue
        
        // 1. (Implicitamente: O resultado do CDB foi determinado no final do Execute do ciclo anterior)
        //    Execute (Write Result)
        execute_and_cdb_stage(current_cycle, cdb_value, cdb_rs_name, cdb_dest_reg);
        
        // 2. Update (Broadcast do CDB e Atualização dos Registradores/RS)
        update_stage(current_cycle, cdb_value, cdb_rs_name, cdb_dest_reg);

        // 3. Issue (Despacho)
        issue_stage(current_cycle, next_instruction_to_issue);

        // Atualiza a contagem de instruções completadas
        completed_instructions = 0;
        for (const auto& instr : instruction_queue) {
            if (instr.completion != -1) {
                completed_instructions++;
            }
        }
        
        // Exibe o estado da arquitetura
        print_instruction_queue();
        print_reservation_stations();
        print_register_status();

        // --- NOVO: Pausa ciclo a ciclo ---
        if (cycle_by_cycle) {
            if (completed_instructions < total_instructions) {
                cout << "\n[Ciclo " << current_cycle << "] Completo. Pressione ENTER para o proximo ciclo ('q' para sair): ";
                string pause_input;
                getline(cin, pause_input);
                if (pause_input == "q" || pause_input == "Q") {
                    cout << "\nSimulacao interrompida pelo usuario no ciclo " << current_cycle << ".\n";
                    break; 
                }
            }
        }
        // --- Fim da Pausa ---

        current_cycle++;
        
        // Proteção contra loop infinito em caso de erro lógico
        if (current_cycle > 200) {
            cout << "\nSimulacao interrompida apos 200 ciclos (limite de seguranca).\n";
            break;
        }
    }
    
    print_separator();
    cout << "### SIMULACAO CONCLUIDA ###\n";
    cout << "Total de ciclos: " << current_cycle - 1 << endl;
}

// --- Main ---

int main() {
    // Configura o formato de saída dos números de ponto flutuante
    cout << fixed << setprecision(2);
    
    // Carrega o arquivo de instruções
    if (!load_instructions("instrucoes.txt")) {
        return 1;
    }
    
    // Inicializa o estado do Tomasulo
    initialize_tomasulo();
    
    // Executa a simulação
    run_simulation();
    
    return 0;
}