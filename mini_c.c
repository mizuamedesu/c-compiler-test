/*
 * Mini C Interpreter
 * 最小限のCインタープリター
 *
 * サポートする機能:
 * - int型変数
 * - 算術演算 (+, -, *, /, %)
 * - 比較演算 (<, >, <=, >=, ==, !=)
 * - 論理演算 (&&, ||, !)
 * - if/else文
 * - while文
 * - 関数定義と呼び出し
 * - print文 (簡易printf)
 * - return文
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_TOKEN_LEN 256
#define MAX_VARS 100
#define MAX_FUNCS 50
#define MAX_PARAMS 10
#define MAX_SOURCE 65536

/* ========== トークン定義 ========== */
typedef enum {
    TOK_EOF,
    TOK_INT,        // int
    TOK_IF,         // if
    TOK_ELSE,       // else
    TOK_WHILE,      // while
    TOK_RETURN,     // return
    TOK_PRINT,      // print
    TOK_IDENT,      // 識別子
    TOK_NUM,        // 数値リテラル
    TOK_PLUS,       // +
    TOK_MINUS,      // -
    TOK_MUL,        // *
    TOK_DIV,        // /
    TOK_MOD,        // %
    TOK_LT,         // <
    TOK_GT,         // >
    TOK_LE,         // <=
    TOK_GE,         // >=
    TOK_EQ,         // ==
    TOK_NE,         // !=
    TOK_ASSIGN,     // =
    TOK_AND,        // &&
    TOK_OR,         // ||
    TOK_NOT,        // !
    TOK_LPAREN,     // (
    TOK_RPAREN,     // )
    TOK_LBRACE,     // {
    TOK_RBRACE,     // }
    TOK_SEMI,       // ;
    TOK_COMMA,      // ,
} TokenType;

typedef struct {
    TokenType type;
    char text[MAX_TOKEN_LEN];
    int value;
} Token;

/* ========== AST定義 ========== */
typedef enum {
    AST_NUM,
    AST_VAR,
    AST_BINOP,
    AST_UNARY,
    AST_ASSIGN,
    AST_IF,
    AST_WHILE,
    AST_BLOCK,
    AST_RETURN,
    AST_PRINT,
    AST_CALL,
    AST_FUNC,
    AST_VARDECL,
    AST_PROGRAM,
} ASTType;

typedef struct AST {
    ASTType type;
    int value;                  // 数値リテラル用
    char name[MAX_TOKEN_LEN];   // 変数名/関数名用
    int op;                     // 演算子用
    struct AST *left;
    struct AST *right;
    struct AST *cond;           // if/while用
    struct AST *then_branch;
    struct AST *else_branch;
    struct AST **stmts;         // ブロック用
    int stmt_count;
    struct AST **args;          // 関数呼び出し引数
    int arg_count;
    char **params;              // 関数パラメータ
    int param_count;
    struct AST *body;           // 関数本体
} AST;

/* ========== グローバル変数 ========== */
static char *source;
static int pos;
static Token current_token;

/* 変数テーブル（スコープスタック） */
typedef struct {
    char name[MAX_TOKEN_LEN];
    int value;
} Variable;

typedef struct Scope {
    Variable vars[MAX_VARS];
    int var_count;
    struct Scope *parent;
} Scope;

/* 関数テーブル */
typedef struct {
    char name[MAX_TOKEN_LEN];
    AST *ast;
} Function;

static Function functions[MAX_FUNCS];
static int func_count = 0;
static int return_value = 0;
static int has_returned = 0;

/* ========== 字句解析（トークナイザー） ========== */
static void skip_whitespace_and_comments(void) {
    while (source[pos]) {
        // 空白をスキップ
        if (isspace(source[pos])) {
            pos++;
            continue;
        }
        // 行コメントをスキップ
        if (source[pos] == '/' && source[pos + 1] == '/') {
            pos += 2;
            while (source[pos] && source[pos] != '\n') pos++;
            continue;
        }
        // ブロックコメントをスキップ
        if (source[pos] == '/' && source[pos + 1] == '*') {
            pos += 2;
            while (source[pos] && !(source[pos] == '*' && source[pos + 1] == '/')) pos++;
            if (source[pos]) pos += 2;
            continue;
        }
        break;
    }
}

static void next_token(void) {
    skip_whitespace_and_comments();

    if (!source[pos]) {
        current_token.type = TOK_EOF;
        return;
    }

    // 数値
    if (isdigit(source[pos])) {
        int i = 0;
        while (isdigit(source[pos])) {
            current_token.text[i++] = source[pos++];
        }
        current_token.text[i] = '\0';
        current_token.type = TOK_NUM;
        current_token.value = atoi(current_token.text);
        return;
    }

    // 識別子・キーワード
    if (isalpha(source[pos]) || source[pos] == '_') {
        int i = 0;
        while (isalnum(source[pos]) || source[pos] == '_') {
            current_token.text[i++] = source[pos++];
        }
        current_token.text[i] = '\0';

        // キーワードチェック
        if (strcmp(current_token.text, "int") == 0) {
            current_token.type = TOK_INT;
        } else if (strcmp(current_token.text, "if") == 0) {
            current_token.type = TOK_IF;
        } else if (strcmp(current_token.text, "else") == 0) {
            current_token.type = TOK_ELSE;
        } else if (strcmp(current_token.text, "while") == 0) {
            current_token.type = TOK_WHILE;
        } else if (strcmp(current_token.text, "return") == 0) {
            current_token.type = TOK_RETURN;
        } else if (strcmp(current_token.text, "print") == 0) {
            current_token.type = TOK_PRINT;
        } else {
            current_token.type = TOK_IDENT;
        }
        return;
    }

    // 2文字演算子
    if (source[pos] == '<' && source[pos + 1] == '=') {
        current_token.type = TOK_LE; pos += 2; return;
    }
    if (source[pos] == '>' && source[pos + 1] == '=') {
        current_token.type = TOK_GE; pos += 2; return;
    }
    if (source[pos] == '=' && source[pos + 1] == '=') {
        current_token.type = TOK_EQ; pos += 2; return;
    }
    if (source[pos] == '!' && source[pos + 1] == '=') {
        current_token.type = TOK_NE; pos += 2; return;
    }
    if (source[pos] == '&' && source[pos + 1] == '&') {
        current_token.type = TOK_AND; pos += 2; return;
    }
    if (source[pos] == '|' && source[pos + 1] == '|') {
        current_token.type = TOK_OR; pos += 2; return;
    }

    // 1文字演算子
    switch (source[pos]) {
        case '+': current_token.type = TOK_PLUS; break;
        case '-': current_token.type = TOK_MINUS; break;
        case '*': current_token.type = TOK_MUL; break;
        case '/': current_token.type = TOK_DIV; break;
        case '%': current_token.type = TOK_MOD; break;
        case '<': current_token.type = TOK_LT; break;
        case '>': current_token.type = TOK_GT; break;
        case '=': current_token.type = TOK_ASSIGN; break;
        case '!': current_token.type = TOK_NOT; break;
        case '(': current_token.type = TOK_LPAREN; break;
        case ')': current_token.type = TOK_RPAREN; break;
        case '{': current_token.type = TOK_LBRACE; break;
        case '}': current_token.type = TOK_RBRACE; break;
        case ';': current_token.type = TOK_SEMI; break;
        case ',': current_token.type = TOK_COMMA; break;
        default:
            fprintf(stderr, "Error: unknown character '%c'\n", source[pos]);
            exit(1);
    }
    current_token.text[0] = source[pos];
    current_token.text[1] = '\0';
    pos++;
}

static void expect(TokenType type) {
    if (current_token.type != type) {
        fprintf(stderr, "Error: unexpected token '%s'\n", current_token.text);
        exit(1);
    }
    next_token();
}

/* ========== AST生成 ========== */
static AST *new_ast(ASTType type) {
    AST *ast = calloc(1, sizeof(AST));
    ast->type = type;
    return ast;
}

/* パーサー関数の前方宣言 */
static AST *parse_expr(void);
static AST *parse_stmt(void);
static AST *parse_block(void);

/* 一次式: 数値、変数、括弧、関数呼び出し */
static AST *parse_primary(void) {
    if (current_token.type == TOK_NUM) {
        AST *ast = new_ast(AST_NUM);
        ast->value = current_token.value;
        next_token();
        return ast;
    }

    if (current_token.type == TOK_IDENT) {
        AST *ast = new_ast(AST_VAR);
        strcpy(ast->name, current_token.text);
        next_token();

        // 関数呼び出しチェック
        if (current_token.type == TOK_LPAREN) {
            ast->type = AST_CALL;
            next_token();
            ast->args = malloc(sizeof(AST *) * MAX_PARAMS);
            ast->arg_count = 0;

            if (current_token.type != TOK_RPAREN) {
                ast->args[ast->arg_count++] = parse_expr();
                while (current_token.type == TOK_COMMA) {
                    next_token();
                    ast->args[ast->arg_count++] = parse_expr();
                }
            }
            expect(TOK_RPAREN);
        }
        return ast;
    }

    if (current_token.type == TOK_LPAREN) {
        next_token();
        AST *ast = parse_expr();
        expect(TOK_RPAREN);
        return ast;
    }

    fprintf(stderr, "Error: unexpected token in primary expression\n");
    exit(1);
}

/* 単項式: -, ! */
static AST *parse_unary(void) {
    if (current_token.type == TOK_MINUS || current_token.type == TOK_NOT) {
        AST *ast = new_ast(AST_UNARY);
        ast->op = current_token.type;
        next_token();
        ast->left = parse_unary();
        return ast;
    }
    return parse_primary();
}

/* 乗除式: *, /, % */
static AST *parse_mul(void) {
    AST *left = parse_unary();
    while (current_token.type == TOK_MUL ||
           current_token.type == TOK_DIV ||
           current_token.type == TOK_MOD) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_unary();
        left = ast;
    }
    return left;
}

/* 加減式: +, - */
static AST *parse_add(void) {
    AST *left = parse_mul();
    while (current_token.type == TOK_PLUS || current_token.type == TOK_MINUS) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_mul();
        left = ast;
    }
    return left;
}

/* 比較式: <, >, <=, >= */
static AST *parse_relational(void) {
    AST *left = parse_add();
    while (current_token.type == TOK_LT || current_token.type == TOK_GT ||
           current_token.type == TOK_LE || current_token.type == TOK_GE) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_add();
        left = ast;
    }
    return left;
}

/* 等値式: ==, != */
static AST *parse_equality(void) {
    AST *left = parse_relational();
    while (current_token.type == TOK_EQ || current_token.type == TOK_NE) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_relational();
        left = ast;
    }
    return left;
}

/* 論理AND: && */
static AST *parse_and(void) {
    AST *left = parse_equality();
    while (current_token.type == TOK_AND) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_equality();
        left = ast;
    }
    return left;
}

/* 論理OR: || */
static AST *parse_or(void) {
    AST *left = parse_and();
    while (current_token.type == TOK_OR) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_and();
        left = ast;
    }
    return left;
}

/* 式全体 */
static AST *parse_expr(void) {
    return parse_or();
}

/* ブロック: { ... } */
static AST *parse_block(void) {
    expect(TOK_LBRACE);
    AST *ast = new_ast(AST_BLOCK);
    ast->stmts = malloc(sizeof(AST *) * 100);
    ast->stmt_count = 0;

    while (current_token.type != TOK_RBRACE && current_token.type != TOK_EOF) {
        ast->stmts[ast->stmt_count++] = parse_stmt();
    }
    expect(TOK_RBRACE);
    return ast;
}

/* 文 */
static AST *parse_stmt(void) {
    // 変数宣言: int x; または int x = expr;
    if (current_token.type == TOK_INT) {
        next_token();
        AST *ast = new_ast(AST_VARDECL);
        strcpy(ast->name, current_token.text);
        expect(TOK_IDENT);

        if (current_token.type == TOK_ASSIGN) {
            next_token();
            ast->left = parse_expr();
        }
        expect(TOK_SEMI);
        return ast;
    }

    // if文
    if (current_token.type == TOK_IF) {
        next_token();
        AST *ast = new_ast(AST_IF);
        expect(TOK_LPAREN);
        ast->cond = parse_expr();
        expect(TOK_RPAREN);
        ast->then_branch = parse_stmt();
        if (current_token.type == TOK_ELSE) {
            next_token();
            ast->else_branch = parse_stmt();
        }
        return ast;
    }

    // while文
    if (current_token.type == TOK_WHILE) {
        next_token();
        AST *ast = new_ast(AST_WHILE);
        expect(TOK_LPAREN);
        ast->cond = parse_expr();
        expect(TOK_RPAREN);
        ast->body = parse_stmt();
        return ast;
    }

    // return文
    if (current_token.type == TOK_RETURN) {
        next_token();
        AST *ast = new_ast(AST_RETURN);
        if (current_token.type != TOK_SEMI) {
            ast->left = parse_expr();
        }
        expect(TOK_SEMI);
        return ast;
    }

    // print文
    if (current_token.type == TOK_PRINT) {
        next_token();
        AST *ast = new_ast(AST_PRINT);
        expect(TOK_LPAREN);
        ast->left = parse_expr();
        expect(TOK_RPAREN);
        expect(TOK_SEMI);
        return ast;
    }

    // ブロック
    if (current_token.type == TOK_LBRACE) {
        return parse_block();
    }

    // 代入または式文
    AST *expr = parse_expr();
    if (current_token.type == TOK_ASSIGN) {
        next_token();
        AST *ast = new_ast(AST_ASSIGN);
        strcpy(ast->name, expr->name);
        ast->left = parse_expr();
        expect(TOK_SEMI);
        free(expr);
        return ast;
    }
    expect(TOK_SEMI);
    return expr;
}

/* 関数定義: int name(params) { body } */
static AST *parse_function(void) {
    expect(TOK_INT);
    AST *ast = new_ast(AST_FUNC);
    strcpy(ast->name, current_token.text);
    expect(TOK_IDENT);
    expect(TOK_LPAREN);

    ast->params = malloc(sizeof(char *) * MAX_PARAMS);
    ast->param_count = 0;

    if (current_token.type != TOK_RPAREN) {
        expect(TOK_INT);
        ast->params[ast->param_count] = malloc(MAX_TOKEN_LEN);
        strcpy(ast->params[ast->param_count++], current_token.text);
        expect(TOK_IDENT);

        while (current_token.type == TOK_COMMA) {
            next_token();
            expect(TOK_INT);
            ast->params[ast->param_count] = malloc(MAX_TOKEN_LEN);
            strcpy(ast->params[ast->param_count++], current_token.text);
            expect(TOK_IDENT);
        }
    }
    expect(TOK_RPAREN);
    ast->body = parse_block();
    return ast;
}

/* プログラム全体のパース */
static AST *parse_program(void) {
    AST *ast = new_ast(AST_PROGRAM);
    ast->stmts = malloc(sizeof(AST *) * MAX_FUNCS);
    ast->stmt_count = 0;

    while (current_token.type != TOK_EOF) {
        ast->stmts[ast->stmt_count++] = parse_function();
    }
    return ast;
}

/* ========== インタープリター ========== */

/* 変数の検索 */
static int *find_var(Scope *scope, const char *name) {
    while (scope) {
        for (int i = 0; i < scope->var_count; i++) {
            if (strcmp(scope->vars[i].name, name) == 0) {
                return &scope->vars[i].value;
            }
        }
        scope = scope->parent;
    }
    return NULL;
}

/* 変数の追加 */
static void add_var(Scope *scope, const char *name, int value) {
    strcpy(scope->vars[scope->var_count].name, name);
    scope->vars[scope->var_count].value = value;
    scope->var_count++;
}

/* 関数の検索 */
static AST *find_func(const char *name) {
    for (int i = 0; i < func_count; i++) {
        if (strcmp(functions[i].name, name) == 0) {
            return functions[i].ast;
        }
    }
    return NULL;
}

/* 式の評価 */
static int eval_expr(AST *ast, Scope *scope);

/* 文の実行 */
static void exec_stmt(AST *ast, Scope *scope) {
    if (has_returned) return;

    switch (ast->type) {
        case AST_VARDECL: {
            int value = ast->left ? eval_expr(ast->left, scope) : 0;
            add_var(scope, ast->name, value);
            break;
        }
        case AST_ASSIGN: {
            int *var = find_var(scope, ast->name);
            if (!var) {
                fprintf(stderr, "Error: undefined variable '%s'\n", ast->name);
                exit(1);
            }
            *var = eval_expr(ast->left, scope);
            break;
        }
        case AST_IF: {
            if (eval_expr(ast->cond, scope)) {
                exec_stmt(ast->then_branch, scope);
            } else if (ast->else_branch) {
                exec_stmt(ast->else_branch, scope);
            }
            break;
        }
        case AST_WHILE: {
            while (!has_returned && eval_expr(ast->cond, scope)) {
                exec_stmt(ast->body, scope);
            }
            break;
        }
        case AST_BLOCK: {
            Scope new_scope = {.var_count = 0, .parent = scope};
            for (int i = 0; i < ast->stmt_count && !has_returned; i++) {
                exec_stmt(ast->stmts[i], &new_scope);
            }
            break;
        }
        case AST_RETURN: {
            return_value = ast->left ? eval_expr(ast->left, scope) : 0;
            has_returned = 1;
            break;
        }
        case AST_PRINT: {
            printf("%d\n", eval_expr(ast->left, scope));
            break;
        }
        default:
            eval_expr(ast, scope);
            break;
    }
}

/* 式の評価 */
static int eval_expr(AST *ast, Scope *scope) {
    switch (ast->type) {
        case AST_NUM:
            return ast->value;

        case AST_VAR: {
            int *var = find_var(scope, ast->name);
            if (!var) {
                fprintf(stderr, "Error: undefined variable '%s'\n", ast->name);
                exit(1);
            }
            return *var;
        }

        case AST_UNARY: {
            int val = eval_expr(ast->left, scope);
            if (ast->op == TOK_MINUS) return -val;
            if (ast->op == TOK_NOT) return !val;
            break;
        }

        case AST_BINOP: {
            int left = eval_expr(ast->left, scope);
            // 短絡評価
            if (ast->op == TOK_AND) return left && eval_expr(ast->right, scope);
            if (ast->op == TOK_OR) return left || eval_expr(ast->right, scope);

            int right = eval_expr(ast->right, scope);
            switch (ast->op) {
                case TOK_PLUS:  return left + right;
                case TOK_MINUS: return left - right;
                case TOK_MUL:   return left * right;
                case TOK_DIV:   return left / right;
                case TOK_MOD:   return left % right;
                case TOK_LT:    return left < right;
                case TOK_GT:    return left > right;
                case TOK_LE:    return left <= right;
                case TOK_GE:    return left >= right;
                case TOK_EQ:    return left == right;
                case TOK_NE:    return left != right;
                default: break;
            }
            break;
        }

        case AST_CALL: {
            AST *func = find_func(ast->name);
            if (!func) {
                fprintf(stderr, "Error: undefined function '%s'\n", ast->name);
                exit(1);
            }

            // 新しいスコープを作成して引数をバインド
            Scope call_scope = {.var_count = 0, .parent = NULL};
            for (int i = 0; i < func->param_count; i++) {
                int arg_val = eval_expr(ast->args[i], scope);
                add_var(&call_scope, func->params[i], arg_val);
            }

            // 関数本体を実行
            has_returned = 0;
            exec_stmt(func->body, &call_scope);
            has_returned = 0;
            return return_value;
        }

        default:
            break;
    }
    return 0;
}

/* プログラムの実行 */
static int run_program(AST *program) {
    // 関数を登録
    for (int i = 0; i < program->stmt_count; i++) {
        AST *func = program->stmts[i];
        strcpy(functions[func_count].name, func->name);
        functions[func_count].ast = func;
        func_count++;
    }

    // main関数を探して実行
    AST *main_func = find_func("main");
    if (!main_func) {
        fprintf(stderr, "Error: main function not found\n");
        return 1;
    }

    Scope global_scope = {.var_count = 0, .parent = NULL};
    has_returned = 0;
    exec_stmt(main_func->body, &global_scope);
    return return_value;
}

/* ========== メイン ========== */
int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <source_file>\n", argv[0]);
        return 1;
    }

    // ソースファイルを読み込む
    FILE *fp = fopen(argv[1], "r");
    if (!fp) {
        fprintf(stderr, "Error: cannot open file '%s'\n", argv[1]);
        return 1;
    }

    source = malloc(MAX_SOURCE);
    size_t len = fread(source, 1, MAX_SOURCE - 1, fp);
    source[len] = '\0';
    fclose(fp);

    // パースと実行
    pos = 0;
    next_token();
    AST *program = parse_program();
    int result = run_program(program);

    free(source);
    return result;
}
