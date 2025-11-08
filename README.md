# Simulador do Algoritmo de Tomasulo em C++

Este simulador implementa o algoritmo de Tomasulo, um esquema dinâmico de escalonamento para processadores superescalares, conforme descrito no livro de Hennessy e Patterson e nos slides de superescalaridade. Ele processa uma fila de instruções e exibe o estado da arquitetura ciclo a ciclo.

## Requisitos de Execução

O simulador é um programa de console escrito em C++. É necessário um compilador C++ (como g++ ou Visual C++) para compilar e executar o código.

## Configuração da Arquitetura

As configurações da arquitetura (unidades funcionais e latências) são definidas como constantes globais no topo do arquivo `TomasuloSimulator.cpp`:

| Componente | Variável | Valor | 
| Estações de Reserva (ADD/SUB) | `N_ADD_RS` | 3 | 
| Estações de Reserva (MUL/DIV) | `N_MUL_RS` | 2 | 
| Latência ADD/SUB | `LATENCY_ADD` | 2 ciclos | 
| Latência MUL | `LATENCY_MUL` | 10 ciclos | 
| Latência DIV | `LATENCY_DIV` | 40 ciclos | 

Os registradores simulados são os de ponto flutuante: `F0, F2, F4, ..., F30`.

## Formato do Arquivo de Entrada (`instrucoes.txt`)

O arquivo de entrada deve conter uma instrução por linha, no formato **OP DEST, SRC1, SRC2**. Os campos devem ser separados por vírgula.

**Instruções suportadas:**

* `ADD.D` (Ponto flutuante - Soma)

* `SUB.D` (Ponto flutuante - Subtração)

* `MUL.D` (Ponto flutuante - Multiplicação)

* `DIV.D` (Ponto flutuante - Divisão)

**Exemplo de entrada:**
```text
MUL.D F0, F2, F4
ADD.D F6, F8, F10
```

## Estruturas de Dados Chave

1. **`struct Instruction`**: Representa uma instrução na fila, rastreando seus ciclos de vida:

   * `issue`: Ciclo de despacho.

   * `start_exec`: Ciclo de início da execução.

   * `write_result`: Ciclo de escrita no CDB.

   * `completion`: Ciclo de conclusão.

2. **`struct ReservationStation`**: Implementa as Estações de Reserva (RS) com todos os campos do algoritmo:

   * `name`: Nome da RS (Ex: "Add1", "Mul2").

   * `busy`: Se a RS está ocupada.

   * `op`: A operação a ser executada.

   * `vj`, `vk`: Valores dos operandos (disponíveis via *bypassing* ou *register file*).

   * `qj`, `qk`: Nomes das RSs que produzirão os operandos (dependência RAW).

   * `time_to_exec`: Contador regressivo para o término da execução.

3. **`struct RegisterStatus`**: Contém o estado de cada registrador do banco (simulando o *Register File* e o *Register Status*):

   * `value`: O valor atual do registrador (Arquivo de Registradores).

   * `qi`: O nome da Estação de Reserva que está reservada para produzir o resultado deste registrador. (Empty se pronto).

## Fluxo do Simulador (Ciclo a Ciclo)

O `run_simulation` executa um loop que simula cada ciclo, aplicando os três estágios do Tomasulo em ordem para o ciclo atual:

1. **Execute & CDB (`execute_and_cdb_stage`)**:

   * Verifica todas as RSs. Se `Qj` e `Qk` estiverem vazios, a execução é iniciada/continuada (`time_to_exec` decrementa).

   * Se `time_to_exec` chega a zero, a RS é marcada para escrita no CDB.

   * O CDB é modelado para aceitar **apenas um resultado** por ciclo.

2. **Update (`update_stage`)**:

   * Se um resultado foi escrito no CDB, ele é transmitido:

     * Qualquer RS que estava esperando pelo resultado (`Qj` ou `Qk` apontando para a RS que acabou de escrever) tem sua dependência resolvida: `Qj`/`Qk` são limpos e `Vj`/`Vk` recebem o valor.

     * O `RegisterStatus` do registrador de destino é atualizado: o `value` recebe o resultado, e o `Qi` é limpo.

3. **Issue (`issue_stage`)**:

   * Tenta despachar a próxima instrução da fila (`next_instruction_to_issue`).

   * Verifica se há uma RS livre do tipo correto.

   * **Renomeação:**

     * Se um operando (`Src1`/`Src2`) tiver um `Qi` não vazio, a dependência é registrada na RS (`Qj`/`Qk` são setados).

     * Se o operando estiver pronto, `Vj`/`Vk` recebem o valor.

   * O `Qi` do registrador de destino (`Dest`) é atualizado para o nome da nova RS.

## Saída do Programa

Para cada ciclo, o simulador exibe o estado completo da arquitetura:

1. **Fila de Instruções**: Mostra os ciclos de `Issue`, `Start Exec`, `Write Result` e `Completion`.

2. **Estações de Reserva**: Exibe o status `Busy`, `Op`, os valores `Vj/Vk`, as dependências `Qj/Qk`, o destino `Dest` e o `Time to Exec`.

3. **Status dos Registradores (RF)**: Exibe o valor do registrador (`Valor (RF)`) e o `Qi` (qual RS está pendente para escrever nele).