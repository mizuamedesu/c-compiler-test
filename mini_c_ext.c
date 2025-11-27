/*
 * Extended Mini C Interpreter
 * 拡張版Cインタープリター（配列・グローバル変数対応）
 *
 * 追加機能:
 * - グローバル変数
 * - 配列宣言 int arr[size];
 * - 配列アクセス arr[index]
 * - 配列引数 func(arr[])
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_TOKEN_LEN 256
#define MAX_VARS 500
#define MAX_FUNCS 100
#define MAX_PARAMS 20
#define MAX_SOURCE 131072
#define MAX_ARRAY_SIZE 5000000

/* ========== トークン定義 ========== */
typedef enum {
    TOK_EOF,
    TOK_INT,
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_RETURN,
    TOK_PRINT,
    TOK_PUTCHAR,
    TOK_IDENT,
    TOK_NUM,
    TOK_PLUS,
    TOK_MINUS,
    TOK_MUL,
    TOK_DIV,
    TOK_MOD,
    TOK_LT,
    TOK_GT,
    TOK_LE,
    TOK_GE,
    TOK_EQ,
    TOK_NE,
    TOK_ASSIGN,
    TOK_AND,
    TOK_OR,
    TOK_NOT,
    TOK_SHL,        // <<
    TOK_SHR,        // >>
    TOK_BAND,       // &
    TOK_BOR,        // |
    TOK_BXOR,       // ^
    TOK_BNOT,       // ~
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_SEMI,
    TOK_COMMA,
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
    AST_ARRAY_ACCESS,
    AST_BINOP,
    AST_UNARY,
    AST_ASSIGN,
    AST_ARRAY_ASSIGN,
    AST_IF,
    AST_WHILE,
    AST_BLOCK,
    AST_RETURN,
    AST_PRINT,
    AST_PUTCHAR,
    AST_CALL,
    AST_FUNC,
    AST_VARDECL,
    AST_ARRAYDECL,
    AST_PROGRAM,
    AST_GLOBAL_VAR,
    AST_GLOBAL_ARRAY,
} ASTType;

typedef struct AST {
    ASTType type;
    int value;
    char name[MAX_TOKEN_LEN];
    int op;
    int array_size;
    struct AST *left;
    struct AST *right;
    struct AST *index;
    struct AST *cond;
    struct AST *then_branch;
    struct AST *else_branch;
    struct AST **stmts;
    int stmt_count;
    struct AST **args;
    int arg_count;
    char **params;
    int *param_is_array;
    int param_count;
    struct AST *body;
} AST;

/* ========== 変数・配列 ========== */
typedef struct {
    char name[MAX_TOKEN_LEN];
    int value;
    int *array_data;
    int array_size;
    int is_array;
} Variable;

typedef struct Scope {
    Variable vars[MAX_VARS];
    int var_count;
    struct Scope *parent;
} Scope;

typedef struct {
    char name[MAX_TOKEN_LEN];
    AST *ast;
} Function;

/* ========== グローバル変数 ========== */
static char *source;
static int pos;
static Token current_token;

static Function functions[MAX_FUNCS];
static int func_count = 0;
static int return_value = 0;
static int has_returned = 0;

static Scope global_scope;  // グローバルスコープ

/* ========== 字句解析 ========== */
static void skip_whitespace_and_comments(void) {
    while (source[pos]) {
        if (isspace(source[pos])) {
            pos++;
            continue;
        }
        if (source[pos] == '/' && source[pos + 1] == '/') {
            pos += 2;
            while (source[pos] && source[pos] != '\n') pos++;
            continue;
        }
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

    if (isalpha(source[pos]) || source[pos] == '_') {
        int i = 0;
        while (isalnum(source[pos]) || source[pos] == '_') {
            current_token.text[i++] = source[pos++];
        }
        current_token.text[i] = '\0';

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
        } else if (strcmp(current_token.text, "putchar") == 0) {
            current_token.type = TOK_PUTCHAR;
        } else {
            current_token.type = TOK_IDENT;
        }
        return;
    }

    if (source[pos] == '<' && source[pos + 1] == '=') { current_token.type = TOK_LE; pos += 2; return; }
    if (source[pos] == '>' && source[pos + 1] == '=') { current_token.type = TOK_GE; pos += 2; return; }
    if (source[pos] == '=' && source[pos + 1] == '=') { current_token.type = TOK_EQ; pos += 2; return; }
    if (source[pos] == '!' && source[pos + 1] == '=') { current_token.type = TOK_NE; pos += 2; return; }
    if (source[pos] == '&' && source[pos + 1] == '&') { current_token.type = TOK_AND; pos += 2; return; }
    if (source[pos] == '|' && source[pos + 1] == '|') { current_token.type = TOK_OR; pos += 2; return; }
    if (source[pos] == '<' && source[pos + 1] == '<') { current_token.type = TOK_SHL; pos += 2; return; }
    if (source[pos] == '>' && source[pos + 1] == '>') { current_token.type = TOK_SHR; pos += 2; return; }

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
        case '[': current_token.type = TOK_LBRACKET; break;
        case ']': current_token.type = TOK_RBRACKET; break;
        case ';': current_token.type = TOK_SEMI; break;
        case ',': current_token.type = TOK_COMMA; break;
        case '&': current_token.type = TOK_BAND; break;
        case '|': current_token.type = TOK_BOR; break;
        case '^': current_token.type = TOK_BXOR; break;
        case '~': current_token.type = TOK_BNOT; break;
        default:
            fprintf(stderr, "Error: unknown character '%c' at position %d\n", source[pos], pos);
            exit(1);
    }
    current_token.text[0] = source[pos];
    current_token.text[1] = '\0';
    pos++;
}

static void expect(TokenType type) {
    if (current_token.type != type) {
        fprintf(stderr, "Error: unexpected token '%s' (expected type %d, got %d)\n",
                current_token.text, type, current_token.type);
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

static AST *parse_expr(void);
static AST *parse_stmt(void);
static AST *parse_block(void);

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

        // 配列アクセス
        if (current_token.type == TOK_LBRACKET) {
            ast->type = AST_ARRAY_ACCESS;
            next_token();
            ast->index = parse_expr();
            expect(TOK_RBRACKET);
            return ast;
        }

        // 関数呼び出し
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

    fprintf(stderr, "Error: unexpected token '%s' in primary expression\n", current_token.text);
    exit(1);
}

static AST *parse_unary(void) {
    if (current_token.type == TOK_MINUS || current_token.type == TOK_NOT || current_token.type == TOK_BNOT) {
        AST *ast = new_ast(AST_UNARY);
        ast->op = current_token.type;
        next_token();
        ast->left = parse_unary();
        return ast;
    }
    return parse_primary();
}

static AST *parse_mul(void) {
    AST *left = parse_unary();
    while (current_token.type == TOK_MUL || current_token.type == TOK_DIV || current_token.type == TOK_MOD) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_unary();
        left = ast;
    }
    return left;
}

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

static AST *parse_shift(void) {
    AST *left = parse_add();
    while (current_token.type == TOK_SHL || current_token.type == TOK_SHR) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_add();
        left = ast;
    }
    return left;
}

static AST *parse_relational(void) {
    AST *left = parse_shift();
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

static AST *parse_band(void) {
    AST *left = parse_equality();
    while (current_token.type == TOK_BAND) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_equality();
        left = ast;
    }
    return left;
}

static AST *parse_bxor(void) {
    AST *left = parse_band();
    while (current_token.type == TOK_BXOR) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_band();
        left = ast;
    }
    return left;
}

static AST *parse_bor(void) {
    AST *left = parse_bxor();
    while (current_token.type == TOK_BOR) {
        AST *ast = new_ast(AST_BINOP);
        ast->op = current_token.type;
        next_token();
        ast->left = left;
        ast->right = parse_bxor();
        left = ast;
    }
    return left;
}

static AST *parse_and(void) {
    AST *left = parse_bor();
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

static AST *parse_expr(void) {
    return parse_or();
}

static AST *parse_block(void) {
    expect(TOK_LBRACE);
    AST *ast = new_ast(AST_BLOCK);
    ast->stmts = malloc(sizeof(AST *) * 1000);
    ast->stmt_count = 0;

    while (current_token.type != TOK_RBRACE && current_token.type != TOK_EOF) {
        ast->stmts[ast->stmt_count++] = parse_stmt();
    }
    expect(TOK_RBRACE);
    return ast;
}

static AST *parse_stmt(void) {
    // 変数/配列宣言
    if (current_token.type == TOK_INT) {
        next_token();
        char name[MAX_TOKEN_LEN];
        strcpy(name, current_token.text);
        expect(TOK_IDENT);

        // 配列宣言 int arr[size];
        if (current_token.type == TOK_LBRACKET) {
            next_token();
            AST *ast = new_ast(AST_ARRAYDECL);
            strcpy(ast->name, name);
            ast->array_size = current_token.value;
            expect(TOK_NUM);
            expect(TOK_RBRACKET);
            expect(TOK_SEMI);
            return ast;
        }

        // 通常の変数宣言
        AST *ast = new_ast(AST_VARDECL);
        strcpy(ast->name, name);
        if (current_token.type == TOK_ASSIGN) {
            next_token();
            ast->left = parse_expr();
        }
        expect(TOK_SEMI);
        return ast;
    }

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

    if (current_token.type == TOK_WHILE) {
        next_token();
        AST *ast = new_ast(AST_WHILE);
        expect(TOK_LPAREN);
        ast->cond = parse_expr();
        expect(TOK_RPAREN);
        ast->body = parse_stmt();
        return ast;
    }

    if (current_token.type == TOK_RETURN) {
        next_token();
        AST *ast = new_ast(AST_RETURN);
        if (current_token.type != TOK_SEMI) {
            ast->left = parse_expr();
        }
        expect(TOK_SEMI);
        return ast;
    }

    if (current_token.type == TOK_PRINT) {
        next_token();
        AST *ast = new_ast(AST_PRINT);
        expect(TOK_LPAREN);
        ast->left = parse_expr();
        expect(TOK_RPAREN);
        expect(TOK_SEMI);
        return ast;
    }

    if (current_token.type == TOK_PUTCHAR) {
        next_token();
        AST *ast = new_ast(AST_PUTCHAR);
        expect(TOK_LPAREN);
        ast->left = parse_expr();
        expect(TOK_RPAREN);
        expect(TOK_SEMI);
        return ast;
    }

    if (current_token.type == TOK_LBRACE) {
        return parse_block();
    }

    // 代入または式文
    AST *expr = parse_expr();

    // 配列への代入 arr[i] = expr
    if (expr->type == AST_ARRAY_ACCESS && current_token.type == TOK_ASSIGN) {
        next_token();
        AST *ast = new_ast(AST_ARRAY_ASSIGN);
        strcpy(ast->name, expr->name);
        ast->index = expr->index;
        ast->left = parse_expr();
        expect(TOK_SEMI);
        free(expr);
        return ast;
    }

    // 通常の変数への代入
    if (expr->type == AST_VAR && current_token.type == TOK_ASSIGN) {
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

// グローバル宣言のパース
static AST *parse_global_decl(void) {
    expect(TOK_INT);
    char name[MAX_TOKEN_LEN];
    strcpy(name, current_token.text);
    expect(TOK_IDENT);

    // 配列
    if (current_token.type == TOK_LBRACKET) {
        next_token();
        AST *ast = new_ast(AST_GLOBAL_ARRAY);
        strcpy(ast->name, name);
        ast->array_size = current_token.value;
        expect(TOK_NUM);
        expect(TOK_RBRACKET);
        expect(TOK_SEMI);
        return ast;
    }

    // 変数
    AST *ast = new_ast(AST_GLOBAL_VAR);
    strcpy(ast->name, name);
    if (current_token.type == TOK_ASSIGN) {
        next_token();
        ast->value = current_token.value;
        expect(TOK_NUM);
    }
    expect(TOK_SEMI);
    return ast;
}

// 関数パース
static AST *parse_function(void) {
    expect(TOK_INT);
    AST *ast = new_ast(AST_FUNC);
    strcpy(ast->name, current_token.text);
    expect(TOK_IDENT);
    expect(TOK_LPAREN);

    ast->params = malloc(sizeof(char *) * MAX_PARAMS);
    ast->param_is_array = malloc(sizeof(int) * MAX_PARAMS);
    ast->param_count = 0;

    if (current_token.type != TOK_RPAREN) {
        expect(TOK_INT);
        ast->params[ast->param_count] = malloc(MAX_TOKEN_LEN);
        strcpy(ast->params[ast->param_count], current_token.text);
        expect(TOK_IDENT);

        // 配列パラメータ int arr[]
        if (current_token.type == TOK_LBRACKET) {
            next_token();
            expect(TOK_RBRACKET);
            ast->param_is_array[ast->param_count] = 1;
        } else {
            ast->param_is_array[ast->param_count] = 0;
        }
        ast->param_count++;

        while (current_token.type == TOK_COMMA) {
            next_token();
            expect(TOK_INT);
            ast->params[ast->param_count] = malloc(MAX_TOKEN_LEN);
            strcpy(ast->params[ast->param_count], current_token.text);
            expect(TOK_IDENT);

            if (current_token.type == TOK_LBRACKET) {
                next_token();
                expect(TOK_RBRACKET);
                ast->param_is_array[ast->param_count] = 1;
            } else {
                ast->param_is_array[ast->param_count] = 0;
            }
            ast->param_count++;
        }
    }
    expect(TOK_RPAREN);
    ast->body = parse_block();
    return ast;
}

// プログラム全体
static AST *parse_program(void) {
    AST *ast = new_ast(AST_PROGRAM);
    ast->stmts = malloc(sizeof(AST *) * 1000);
    ast->stmt_count = 0;

    while (current_token.type != TOK_EOF) {
        // int の次を見て関数かグローバル変数か判断
        if (current_token.type == TOK_INT) {
            int saved_pos = pos;
            Token saved_token = current_token;

            next_token();  // int の次
            next_token();  // 識別子の次

            if (current_token.type == TOK_LPAREN) {
                // 関数
                pos = saved_pos;
                current_token = saved_token;
                next_token();
                pos = saved_pos;
                current_token = saved_token;
                ast->stmts[ast->stmt_count++] = parse_function();
            } else {
                // グローバル変数/配列
                pos = saved_pos;
                current_token = saved_token;
                next_token();
                pos = saved_pos;
                current_token = saved_token;
                ast->stmts[ast->stmt_count++] = parse_global_decl();
            }
        } else {
            fprintf(stderr, "Error: unexpected token at top level: %s\n", current_token.text);
            exit(1);
        }
    }
    return ast;
}

/* ========== インタープリター ========== */

static Variable *find_var_in_scope(Scope *scope, const char *name) {
    for (int i = 0; i < scope->var_count; i++) {
        if (strcmp(scope->vars[i].name, name) == 0) {
            return &scope->vars[i];
        }
    }
    return NULL;
}

static Variable *find_var(Scope *scope, const char *name) {
    while (scope) {
        Variable *v = find_var_in_scope(scope, name);
        if (v) return v;
        scope = scope->parent;
    }
    // グローバルスコープも検索
    return find_var_in_scope(&global_scope, name);
}

static void add_var(Scope *scope, const char *name, int value) {
    strcpy(scope->vars[scope->var_count].name, name);
    scope->vars[scope->var_count].value = value;
    scope->vars[scope->var_count].is_array = 0;
    scope->vars[scope->var_count].array_data = NULL;
    scope->var_count++;
}

static void add_array(Scope *scope, const char *name, int size) {
    strcpy(scope->vars[scope->var_count].name, name);
    scope->vars[scope->var_count].is_array = 1;
    scope->vars[scope->var_count].array_size = size;
    scope->vars[scope->var_count].array_data = calloc(size, sizeof(int));
    scope->var_count++;
}

static void add_array_ref(Scope *scope, const char *name, int *data, int size) {
    strcpy(scope->vars[scope->var_count].name, name);
    scope->vars[scope->var_count].is_array = 1;
    scope->vars[scope->var_count].array_size = size;
    scope->vars[scope->var_count].array_data = data;
    scope->var_count++;
}

static AST *find_func(const char *name) {
    for (int i = 0; i < func_count; i++) {
        if (strcmp(functions[i].name, name) == 0) {
            return functions[i].ast;
        }
    }
    return NULL;
}

static int eval_expr(AST *ast, Scope *scope);
static void exec_stmt(AST *ast, Scope *scope);

static void exec_stmt(AST *ast, Scope *scope) {
    if (has_returned) return;

    switch (ast->type) {
        case AST_VARDECL: {
            int value = ast->left ? eval_expr(ast->left, scope) : 0;
            add_var(scope, ast->name, value);
            break;
        }
        case AST_ARRAYDECL: {
            add_array(scope, ast->name, ast->array_size);
            break;
        }
        case AST_ASSIGN: {
            Variable *var = find_var(scope, ast->name);
            if (!var) {
                fprintf(stderr, "Error: undefined variable '%s'\n", ast->name);
                exit(1);
            }
            var->value = eval_expr(ast->left, scope);
            break;
        }
        case AST_ARRAY_ASSIGN: {
            Variable *var = find_var(scope, ast->name);
            if (!var || !var->is_array) {
                fprintf(stderr, "Error: undefined array '%s'\n", ast->name);
                exit(1);
            }
            int idx = eval_expr(ast->index, scope);
            if (idx < 0 || idx >= var->array_size) {
                fprintf(stderr, "Error: array index out of bounds: %d (size=%d)\n", idx, var->array_size);
                exit(1);
            }
            var->array_data[idx] = eval_expr(ast->left, scope);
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
        case AST_PUTCHAR: {
            putchar(eval_expr(ast->left, scope));
            break;
        }
        default:
            eval_expr(ast, scope);
            break;
    }
}

static int eval_expr(AST *ast, Scope *scope) {
    switch (ast->type) {
        case AST_NUM:
            return ast->value;

        case AST_VAR: {
            Variable *var = find_var(scope, ast->name);
            if (!var) {
                fprintf(stderr, "Error: undefined variable '%s'\n", ast->name);
                exit(1);
            }
            return var->value;
        }

        case AST_ARRAY_ACCESS: {
            Variable *var = find_var(scope, ast->name);
            if (!var || !var->is_array) {
                fprintf(stderr, "Error: undefined array '%s'\n", ast->name);
                exit(1);
            }
            int idx = eval_expr(ast->index, scope);
            if (idx < 0 || idx >= var->array_size) {
                fprintf(stderr, "Error: array index out of bounds: %d (size=%d)\n", idx, var->array_size);
                exit(1);
            }
            return var->array_data[idx];
        }

        case AST_UNARY: {
            int val = eval_expr(ast->left, scope);
            if (ast->op == TOK_MINUS) return -val;
            if (ast->op == TOK_NOT) return !val;
            if (ast->op == TOK_BNOT) return ~val;
            break;
        }

        case AST_BINOP: {
            int left = eval_expr(ast->left, scope);
            if (ast->op == TOK_AND) return left && eval_expr(ast->right, scope);
            if (ast->op == TOK_OR) return left || eval_expr(ast->right, scope);

            int right = eval_expr(ast->right, scope);
            switch (ast->op) {
                case TOK_PLUS:  return left + right;
                case TOK_MINUS: return left - right;
                case TOK_MUL:   return left * right;
                case TOK_DIV:   return right ? left / right : 0;
                case TOK_MOD:   return right ? left % right : 0;
                case TOK_LT:    return left < right;
                case TOK_GT:    return left > right;
                case TOK_LE:    return left <= right;
                case TOK_GE:    return left >= right;
                case TOK_EQ:    return left == right;
                case TOK_NE:    return left != right;
                case TOK_SHL:   return left << right;
                case TOK_SHR:   return left >> right;
                case TOK_BAND:  return left & right;
                case TOK_BOR:   return left | right;
                case TOK_BXOR:  return left ^ right;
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

            Scope call_scope = {.var_count = 0, .parent = NULL};

            for (int i = 0; i < func->param_count; i++) {
                if (func->param_is_array[i]) {
                    // 配列参照を渡す
                    AST *arg = ast->args[i];
                    Variable *arr = find_var(scope, arg->name);
                    if (!arr || !arr->is_array) {
                        fprintf(stderr, "Error: expected array for parameter '%s'\n", func->params[i]);
                        exit(1);
                    }
                    add_array_ref(&call_scope, func->params[i], arr->array_data, arr->array_size);
                } else {
                    int arg_val = eval_expr(ast->args[i], scope);
                    add_var(&call_scope, func->params[i], arg_val);
                }
            }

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

static int run_program(AST *program) {
    global_scope.var_count = 0;
    global_scope.parent = NULL;

    // グローバル変数と関数を登録
    for (int i = 0; i < program->stmt_count; i++) {
        AST *stmt = program->stmts[i];
        if (stmt->type == AST_GLOBAL_VAR) {
            add_var(&global_scope, stmt->name, stmt->value);
        } else if (stmt->type == AST_GLOBAL_ARRAY) {
            add_array(&global_scope, stmt->name, stmt->array_size);
        } else if (stmt->type == AST_FUNC) {
            strcpy(functions[func_count].name, stmt->name);
            functions[func_count].ast = stmt;
            func_count++;
        }
    }

    AST *main_func = find_func("main");
    if (!main_func) {
        fprintf(stderr, "Error: main function not found\n");
        return 1;
    }

    Scope main_scope = {.var_count = 0, .parent = NULL};
    has_returned = 0;
    exec_stmt(main_func->body, &main_scope);
    return return_value;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <source_file>\n", argv[0]);
        return 1;
    }

    FILE *fp = fopen(argv[1], "r");
    if (!fp) {
        fprintf(stderr, "Error: cannot open file '%s'\n", argv[1]);
        return 1;
    }

    source = malloc(MAX_SOURCE);
    size_t len = fread(source, 1, MAX_SOURCE - 1, fp);
    source[len] = '\0';
    fclose(fp);

    pos = 0;
    next_token();
    AST *program = parse_program();
    int result = run_program(program);

    free(source);
    return result;
}
