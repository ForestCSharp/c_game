#pragma once

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "basic_types.h"
#include "math/real.h"
#include "memory/arena.h"

// ---- Scene Arena Helpers (8-byte aligned, zeroed) ---- //

static inline void* scene_arena_alloc(Arena* arena, u64 size)
{
	const u64 aligned_size = (size + 7ULL) & ~7ULL;
	void* ptr = arena_alloc(arena, aligned_size > 0 ? aligned_size : 8ULL);
	if (ptr && aligned_size > 0)
	{
		memset(ptr, 0, aligned_size);
	}
	return ptr;
}

static inline char* scene_arena_strndup(Arena* arena, const char* src, size_t len)
{
	char* dst = (char*)scene_arena_alloc(arena, (u64)len + 1ULL);
	if (len > 0)
	{
		memcpy(dst, src, len);
	}
	dst[len] = '\0';
	return dst;
}

// ---- Tokens ---- //

typedef enum SceneTokenKind
{
	SCENE_TOK_EOF = 0,
	SCENE_TOK_ERROR,

	SCENE_TOK_IDENT,
	SCENE_TOK_NUMBER,
	SCENE_TOK_STRING,

	// Keywords
	SCENE_TOK_KW_SCENE,
	SCENE_TOK_KW_ENTITY,
	SCENE_TOK_KW_CONSTRAINT,
	SCENE_TOK_KW_LET,
	SCENE_TOK_KW_TRUE,
	SCENE_TOK_KW_FALSE,

	// Delimiters
	SCENE_TOK_LBRACE,    // {
	SCENE_TOK_RBRACE,    // }
	SCENE_TOK_LPAREN,    // (
	SCENE_TOK_RPAREN,    // )
	SCENE_TOK_LBRACKET,  // [
	SCENE_TOK_RBRACKET,  // ]
	SCENE_TOK_COMMA,     // ,
	SCENE_TOK_COLON,     // :
	SCENE_TOK_SEMI,      // ;
	SCENE_TOK_DOT,       // .

	// Operators
	SCENE_TOK_PLUS,      // +
	SCENE_TOK_MINUS,     // -
	SCENE_TOK_STAR,      // *
	SCENE_TOK_SLASH,     // /
	SCENE_TOK_ASSIGN,    // =
} SceneTokenKind;

typedef struct SceneToken
{
	SceneTokenKind kind;
	const char* start;
	size_t length;
	i32 line;
	i32 col;
} SceneToken;

// ---- AST Nodes ---- //

typedef struct SceneExpr SceneExpr;
typedef struct SceneStmt SceneStmt;

typedef struct SceneField
{
	const char* name;
	i32 line;
	i32 col;
	bool is_block;
	SceneExpr* value;
	struct SceneField* sub_fields;
	struct SceneField* next;
} SceneField;

typedef struct SceneComponentBlock
{
	const char* name;
	i32 line;
	i32 col;
	SceneField* fields;
	struct SceneComponentBlock* next;
} SceneComponentBlock;

typedef struct SceneExprListNode
{
	SceneExpr* expr;
	struct SceneExprListNode* next;
} SceneExprListNode;

typedef enum SceneExprKind
{
	SCENE_EXPR_NUMBER,
	SCENE_EXPR_BOOL,
	SCENE_EXPR_STRING,
	SCENE_EXPR_IDENT,
	SCENE_EXPR_POINT_LIST,
	SCENE_EXPR_UNARY,
	SCENE_EXPR_BINARY,
	SCENE_EXPR_CALL,
	SCENE_EXPR_MEMBER,
	SCENE_EXPR_ENTITY,
} SceneExprKind;

struct SceneExpr
{
	SceneExprKind kind;
	i32 line;
	i32 col;
	union
	{
		real number_val;
		bool bool_val;
		const char* string_val;
		const char* ident_name;
		struct { SceneExprListNode* items; i32 count; } point_list;
		struct { SceneTokenKind op; SceneExpr* operand; } unary;
		struct { SceneTokenKind op; SceneExpr* left; SceneExpr* right; } binary;
		struct { SceneExpr* callee; SceneExprListNode* args; i32 arg_count; } call;
		struct { SceneExpr* target; const char* member; } member;
		struct { const char* name; SceneComponentBlock* components; } entity;
	};
};

typedef enum SceneStmtKind
{
	SCENE_STMT_SCENE,
	SCENE_STMT_LET,
	SCENE_STMT_CONSTRAINT,
	SCENE_STMT_EXPR,
} SceneStmtKind;

struct SceneStmt
{
	SceneStmtKind kind;
	i32 line;
	i32 col;
	union
	{
		struct { SceneField* fields; } scene_block;
		struct { const char* name; SceneExpr* value; } let_stmt;
		struct { const char* type_name; SceneField* fields; } constraint_stmt;
		struct { SceneExpr* expr; } expr_stmt;
	};
	struct SceneStmt* next;
};

typedef struct SceneAst
{
	SceneStmt* statements;
} SceneAst;

// ---- Parser State ---- //

typedef struct SceneParser
{
	const char* source;
	const char* cursor;
	i32 line;
	i32 col;

	SceneToken current;
	SceneToken previous;

	Arena* arena;
	bool has_error;
	char* error_buf;
	size_t error_buf_size;
	i32 depth;
} SceneParser;

enum { SCENE_PARSER_MAX_DEPTH = 128 };

static void scene_parser_error(SceneParser* p, i32 line, i32 col, const char* fmt, ...)
{
	if (p->has_error) { return; }
	p->has_error = true;
	if (!p->error_buf || p->error_buf_size == 0) { return; }

	int prefix = snprintf(p->error_buf, p->error_buf_size, "line %d:%d: ", line, col);
	if (prefix < 0 || (size_t)prefix >= p->error_buf_size) { return; }

	va_list args;
	va_start(args, fmt);
	vsnprintf(p->error_buf + prefix, p->error_buf_size - (size_t)prefix, fmt, args);
	va_end(args);
}

static char scene_lexer_peek(const SceneParser* p)
{
	return *p->cursor;
}

static char scene_lexer_peek_next(const SceneParser* p)
{
	return *p->cursor != '\0' ? p->cursor[1] : '\0';
}

static char scene_lexer_advance_char(SceneParser* p)
{
	char c = *p->cursor;
	if (c == '\0') { return '\0'; }
	p->cursor++;
	if (c == '\n')
	{
		p->line++;
		p->col = 1;
	}
	else
	{
		p->col++;
	}
	return c;
}

static void scene_lexer_skip_whitespace_and_comments(SceneParser* p)
{
	for (;;)
	{
		char c = scene_lexer_peek(p);
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			scene_lexer_advance_char(p);
			continue;
		}
		if (c == '/' && scene_lexer_peek_next(p) == '/')
		{
			while (scene_lexer_peek(p) != '\0' && scene_lexer_peek(p) != '\n')
			{
				scene_lexer_advance_char(p);
			}
			continue;
		}
		if (c == '/' && scene_lexer_peek_next(p) == '*')
		{
			const i32 start_line = p->line;
			const i32 start_col = p->col;
			scene_lexer_advance_char(p);
			scene_lexer_advance_char(p);
			bool closed = false;
			while (scene_lexer_peek(p) != '\0')
			{
				if (scene_lexer_peek(p) == '*' && scene_lexer_peek_next(p) == '/')
				{
					scene_lexer_advance_char(p);
					scene_lexer_advance_char(p);
					closed = true;
					break;
				}
				scene_lexer_advance_char(p);
			}
			if (!closed)
			{
				scene_parser_error(p, start_line, start_col, "unterminated block comment");
				return;
			}
			continue;
		}
		break;
	}
}

static bool scene_tok_matches(const char* start, size_t len, const char* kw)
{
	return strlen(kw) == len && memcmp(start, kw, len) == 0;
}

static SceneTokenKind scene_ident_or_keyword(const char* start, size_t len)
{
	if (scene_tok_matches(start, len, "scene"))      { return SCENE_TOK_KW_SCENE; }
	if (scene_tok_matches(start, len, "entity"))     { return SCENE_TOK_KW_ENTITY; }
	if (scene_tok_matches(start, len, "constraint")) { return SCENE_TOK_KW_CONSTRAINT; }
	if (scene_tok_matches(start, len, "let"))        { return SCENE_TOK_KW_LET; }
	if (scene_tok_matches(start, len, "true"))       { return SCENE_TOK_KW_TRUE; }
	if (scene_tok_matches(start, len, "false"))      { return SCENE_TOK_KW_FALSE; }
	return SCENE_TOK_IDENT;
}

static SceneToken scene_lexer_next(SceneParser* p)
{
	scene_lexer_skip_whitespace_and_comments(p);
	if (p->has_error)
	{
		return (SceneToken){ .kind = SCENE_TOK_ERROR, .start = p->cursor, .line = p->line, .col = p->col };
	}

	const char* start = p->cursor;
	const i32 line = p->line;
	const i32 col = p->col;
	const char c = scene_lexer_peek(p);

	if (c == '\0')
	{
		return (SceneToken){ .kind = SCENE_TOK_EOF, .start = start, .length = 0, .line = line, .col = col };
	}

	if (isalpha((unsigned char)c) || c == '_')
	{
		while (isalnum((unsigned char)scene_lexer_peek(p)) || scene_lexer_peek(p) == '_')
		{
			scene_lexer_advance_char(p);
		}
		const size_t len = (size_t)(p->cursor - start);
		return (SceneToken){
			.kind = scene_ident_or_keyword(start, len),
			.start = start,
			.length = len,
			.line = line,
			.col = col,
		};
	}

	if (isdigit((unsigned char)c))
	{
		while (isdigit((unsigned char)scene_lexer_peek(p)))
		{
			scene_lexer_advance_char(p);
		}
		if (scene_lexer_peek(p) == '.' && isdigit((unsigned char)scene_lexer_peek_next(p)))
		{
			scene_lexer_advance_char(p);
			while (isdigit((unsigned char)scene_lexer_peek(p)))
			{
				scene_lexer_advance_char(p);
			}
		}
		return (SceneToken){
			.kind = SCENE_TOK_NUMBER,
			.start = start,
			.length = (size_t)(p->cursor - start),
			.line = line,
			.col = col,
		};
	}

	if (c == '"')
	{
		scene_lexer_advance_char(p);
		while (scene_lexer_peek(p) != '\0' && scene_lexer_peek(p) != '"')
		{
			if (scene_lexer_peek(p) == '\n')
			{
				scene_parser_error(p, line, col, "unterminated string literal");
				return (SceneToken){ .kind = SCENE_TOK_ERROR, .start = start, .line = line, .col = col };
			}
			if (scene_lexer_peek(p) == '\\')
			{
				scene_lexer_advance_char(p);
				if (scene_lexer_peek(p) == '\0') { break; }
			}
			scene_lexer_advance_char(p);
		}
		if (scene_lexer_peek(p) != '"')
		{
			scene_parser_error(p, line, col, "unterminated string literal");
			return (SceneToken){ .kind = SCENE_TOK_ERROR, .start = start, .line = line, .col = col };
		}
		scene_lexer_advance_char(p);
		return (SceneToken){
			.kind = SCENE_TOK_STRING,
			.start = start,
			.length = (size_t)(p->cursor - start),
			.line = line,
			.col = col,
		};
	}

	scene_lexer_advance_char(p);
	SceneTokenKind kind = SCENE_TOK_ERROR;
	switch (c)
	{
		case '{': kind = SCENE_TOK_LBRACE; break;
		case '}': kind = SCENE_TOK_RBRACE; break;
		case '(': kind = SCENE_TOK_LPAREN; break;
		case ')': kind = SCENE_TOK_RPAREN; break;
		case '[': kind = SCENE_TOK_LBRACKET; break;
		case ']': kind = SCENE_TOK_RBRACKET; break;
		case ',': kind = SCENE_TOK_COMMA; break;
		case ':': kind = SCENE_TOK_COLON; break;
		case ';': kind = SCENE_TOK_SEMI; break;
		case '.': kind = SCENE_TOK_DOT; break;
		case '+': kind = SCENE_TOK_PLUS; break;
		case '-': kind = SCENE_TOK_MINUS; break;
		case '*': kind = SCENE_TOK_STAR; break;
		case '/': kind = SCENE_TOK_SLASH; break;
		case '=': kind = SCENE_TOK_ASSIGN; break;
		default:
			scene_parser_error(p, line, col, "unexpected character '%c'", c);
			break;
	}

	return (SceneToken){
		.kind = kind,
		.start = start,
		.length = (size_t)(p->cursor - start),
		.line = line,
		.col = col,
	};
}

static void scene_parser_advance(SceneParser* p)
{
	p->previous = p->current;
	p->current = scene_lexer_next(p);
}

static bool scene_parser_check(const SceneParser* p, SceneTokenKind kind)
{
	return p->current.kind == kind;
}

static bool scene_parser_match(SceneParser* p, SceneTokenKind kind)
{
	if (!scene_parser_check(p, kind)) { return false; }
	scene_parser_advance(p);
	return true;
}

static bool scene_parser_expect(SceneParser* p, SceneTokenKind kind, const char* expected_desc)
{
	if (scene_parser_match(p, kind)) { return true; }
	scene_parser_error(p, p->current.line, p->current.col, "expected %s, got '%.*s'",
		expected_desc, (int)p->current.length, p->current.start ? p->current.start : "<eof>");
	return false;
}

static real scene_parse_real_literal(const char* text, size_t len)
{
	bool is_integer = true;
	for (size_t i = 0; i < len; ++i)
	{
		if (text[i] == '.') { is_integer = false; break; }
	}
	char buf[64];
	if (len >= sizeof(buf)) { len = sizeof(buf) - 1; }
	memcpy(buf, text, len);
	buf[len] = '\0';

	if (is_integer) { return real_from_i64(strtoll(buf, NULL, 10)); }
	return real_from_f64(strtod(buf, NULL));
}

static char* scene_unescape_string(Arena* arena, const char* raw, size_t raw_len)
{
	assert(raw_len >= 2);
	const char* inner = raw + 1;
	const size_t inner_len = raw_len - 2;
	char* out = (char*)scene_arena_alloc(arena, (u64)inner_len + 1ULL);
	size_t out_i = 0;
	for (size_t i = 0; i < inner_len; ++i)
	{
		if (inner[i] == '\\' && i + 1 < inner_len)
		{
			++i;
			switch (inner[i])
			{
				case 'n':  out[out_i++] = '\n'; break;
				case 't':  out[out_i++] = '\t'; break;
				case 'r':  out[out_i++] = '\r'; break;
				case '\\': out[out_i++] = '\\'; break;
				case '"':  out[out_i++] = '"';  break;
				default:   out[out_i++] = inner[i]; break;
			}
		}
		else
		{
			out[out_i++] = inner[i];
		}
	}
	out[out_i] = '\0';
	return out;
}

static SceneExpr* scene_parse_expr(SceneParser* p);

static SceneExpr* scene_make_expr(SceneParser* p, SceneExprKind kind, i32 line, i32 col)
{
	SceneExpr* e = (SceneExpr*)scene_arena_alloc(p->arena, sizeof(SceneExpr));
	e->kind = kind;
	e->line = line;
	e->col = col;
	return e;
}

static SceneField* scene_parse_field_list(SceneParser* p)
{
	SceneField* head = NULL;
	SceneField** tail = &head;

	while (!p->has_error && !scene_parser_check(p, SCENE_TOK_RBRACE) && !scene_parser_check(p, SCENE_TOK_EOF))
	{
		if (!scene_parser_expect(p, SCENE_TOK_IDENT, "field name")) { return NULL; }
		const SceneToken name_tok = p->previous;
		SceneField* field = (SceneField*)scene_arena_alloc(p->arena, sizeof(SceneField));
		field->name = scene_arena_strndup(p->arena, name_tok.start, name_tok.length);
		field->line = name_tok.line;
		field->col = name_tok.col;

		if (scene_parser_match(p, SCENE_TOK_LBRACE))
		{
			field->is_block = true;
			field->sub_fields = scene_parse_field_list(p);
			if (!scene_parser_expect(p, SCENE_TOK_RBRACE, "'}' after nested field block")) { return NULL; }
		}
		else
		{
			if (!scene_parser_expect(p, SCENE_TOK_COLON, "':' after field name")) { return NULL; }
			field->value = scene_parse_expr(p);
			if (p->has_error) { return NULL; }
		}

		if (!scene_parser_match(p, SCENE_TOK_COMMA))
		{
			scene_parser_match(p, SCENE_TOK_SEMI);
		}

		*tail = field;
		tail = &field->next;
	}
	return head;
}

static SceneExpr* scene_parse_entity_expr(SceneParser* p)
{
	const i32 line = p->previous.line;
	const i32 col = p->previous.col;
	const char* name = NULL;
	if (scene_parser_match(p, SCENE_TOK_IDENT))
	{
		name = scene_arena_strndup(p->arena, p->previous.start, p->previous.length);
	}
	if (!scene_parser_expect(p, SCENE_TOK_LBRACE, "'{' to start entity block")) { return NULL; }

	SceneComponentBlock* head = NULL;
	SceneComponentBlock** tail = &head;
	while (!p->has_error && !scene_parser_check(p, SCENE_TOK_RBRACE) && !scene_parser_check(p, SCENE_TOK_EOF))
	{
		if (!scene_parser_expect(p, SCENE_TOK_IDENT, "component name")) { return NULL; }
		const SceneToken comp_tok = p->previous;
		if (!scene_parser_expect(p, SCENE_TOK_LBRACE, "'{' after component name")) { return NULL; }

		SceneComponentBlock* comp = (SceneComponentBlock*)scene_arena_alloc(p->arena, sizeof(SceneComponentBlock));
		comp->name = scene_arena_strndup(p->arena, comp_tok.start, comp_tok.length);
		comp->line = comp_tok.line;
		comp->col = comp_tok.col;
		comp->fields = scene_parse_field_list(p);
		if (!scene_parser_expect(p, SCENE_TOK_RBRACE, "'}' after component block")) { return NULL; }

		*tail = comp;
		tail = &comp->next;
	}

	if (!scene_parser_expect(p, SCENE_TOK_RBRACE, "'}' after entity block")) { return NULL; }

	SceneExpr* expr = scene_make_expr(p, SCENE_EXPR_ENTITY, line, col);
	expr->entity.name = name;
	expr->entity.components = head;
	return expr;
}

static SceneExpr* scene_parse_primary(SceneParser* p)
{
	if (p->has_error) { return NULL; }
	if (p->depth >= SCENE_PARSER_MAX_DEPTH)
	{
		scene_parser_error(p, p->current.line, p->current.col, "expression nesting too deep");
		return NULL;
	}

	if (scene_parser_match(p, SCENE_TOK_NUMBER))
	{
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_NUMBER, p->previous.line, p->previous.col);
		e->number_val = scene_parse_real_literal(p->previous.start, p->previous.length);
		return e;
	}
	if (scene_parser_match(p, SCENE_TOK_KW_TRUE))
	{
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_BOOL, p->previous.line, p->previous.col);
		e->bool_val = true;
		return e;
	}
	if (scene_parser_match(p, SCENE_TOK_KW_FALSE))
	{
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_BOOL, p->previous.line, p->previous.col);
		e->bool_val = false;
		return e;
	}
	if (scene_parser_match(p, SCENE_TOK_STRING))
	{
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_STRING, p->previous.line, p->previous.col);
		e->string_val = scene_unescape_string(p->arena, p->previous.start, p->previous.length);
		return e;
	}
	if (scene_parser_match(p, SCENE_TOK_IDENT))
	{
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_IDENT, p->previous.line, p->previous.col);
		e->ident_name = scene_arena_strndup(p->arena, p->previous.start, p->previous.length);
		return e;
	}
	if (scene_parser_match(p, SCENE_TOK_KW_ENTITY))
	{
		return scene_parse_entity_expr(p);
	}
	if (scene_parser_match(p, SCENE_TOK_LPAREN))
	{
		p->depth++;
		SceneExpr* inner = scene_parse_expr(p);
		p->depth--;
		if (!scene_parser_expect(p, SCENE_TOK_RPAREN, "')'")) { return NULL; }
		return inner;
	}
	if (scene_parser_match(p, SCENE_TOK_LBRACKET))
	{
		const i32 line = p->previous.line;
		const i32 col = p->previous.col;
		SceneExprListNode* head = NULL;
		SceneExprListNode** tail = &head;
		i32 count = 0;

		p->depth++;
		while (!p->has_error && !scene_parser_check(p, SCENE_TOK_RBRACKET) && !scene_parser_check(p, SCENE_TOK_EOF))
		{
			SceneExpr* item = scene_parse_expr(p);
			if (p->has_error) { p->depth--; return NULL; }
			SceneExprListNode* node = (SceneExprListNode*)scene_arena_alloc(p->arena, sizeof(SceneExprListNode));
			node->expr = item;
			*tail = node;
			tail = &node->next;
			count++;
			if (!scene_parser_match(p, SCENE_TOK_COMMA)) { break; }
		}
		p->depth--;

		if (!scene_parser_expect(p, SCENE_TOK_RBRACKET, "']'")) { return NULL; }
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_POINT_LIST, line, col);
		e->point_list.items = head;
		e->point_list.count = count;
		return e;
	}

	scene_parser_error(p, p->current.line, p->current.col, "expected expression, got '%.*s'",
		(int)p->current.length, p->current.start ? p->current.start : "<eof>");
	return NULL;
}

static SceneExpr* scene_parse_postfix(SceneParser* p)
{
	SceneExpr* expr = scene_parse_primary(p);
	while (!p->has_error && expr)
	{
		if (scene_parser_match(p, SCENE_TOK_LPAREN))
		{
			const i32 line = p->previous.line;
			const i32 col = p->previous.col;
			SceneExprListNode* head = NULL;
			SceneExprListNode** tail = &head;
			i32 arg_count = 0;

			p->depth++;
			while (!p->has_error && !scene_parser_check(p, SCENE_TOK_RPAREN) && !scene_parser_check(p, SCENE_TOK_EOF))
			{
				SceneExpr* arg = scene_parse_expr(p);
				if (p->has_error) { p->depth--; return NULL; }
				SceneExprListNode* node = (SceneExprListNode*)scene_arena_alloc(p->arena, sizeof(SceneExprListNode));
				node->expr = arg;
				*tail = node;
				tail = &node->next;
				arg_count++;
				if (!scene_parser_match(p, SCENE_TOK_COMMA)) { break; }
			}
			p->depth--;

			if (!scene_parser_expect(p, SCENE_TOK_RPAREN, "')' after arguments")) { return NULL; }
			SceneExpr* call = scene_make_expr(p, SCENE_EXPR_CALL, line, col);
			call->call.callee = expr;
			call->call.args = head;
			call->call.arg_count = arg_count;
			expr = call;
		}
		else if (scene_parser_match(p, SCENE_TOK_DOT))
		{
			const i32 line = p->previous.line;
			const i32 col = p->previous.col;
			if (!scene_parser_expect(p, SCENE_TOK_IDENT, "member name after '.'")) { return NULL; }
			SceneExpr* mem = scene_make_expr(p, SCENE_EXPR_MEMBER, line, col);
			mem->member.target = expr;
			mem->member.member = scene_arena_strndup(p->arena, p->previous.start, p->previous.length);
			expr = mem;
		}
		else
		{
			break;
		}
	}
	return expr;
}

static SceneExpr* scene_parse_unary(SceneParser* p)
{
	if (scene_parser_match(p, SCENE_TOK_MINUS))
	{
		const SceneToken op = p->previous;
		p->depth++;
		SceneExpr* operand = scene_parse_unary(p);
		p->depth--;
		if (p->has_error) { return NULL; }
		SceneExpr* e = scene_make_expr(p, SCENE_EXPR_UNARY, op.line, op.col);
		e->unary.op = op.kind;
		e->unary.operand = operand;
		return e;
	}
	return scene_parse_postfix(p);
}

static SceneExpr* scene_parse_multiplicative(SceneParser* p)
{
	SceneExpr* left = scene_parse_unary(p);
	while (!p->has_error && (scene_parser_match(p, SCENE_TOK_STAR) || scene_parser_match(p, SCENE_TOK_SLASH)))
	{
		const SceneToken op = p->previous;
		SceneExpr* right = scene_parse_unary(p);
		if (p->has_error) { return NULL; }
		SceneExpr* bin = scene_make_expr(p, SCENE_EXPR_BINARY, op.line, op.col);
		bin->binary.op = op.kind;
		bin->binary.left = left;
		bin->binary.right = right;
		left = bin;
	}
	return left;
}

static SceneExpr* scene_parse_expr(SceneParser* p)
{
	SceneExpr* left = scene_parse_multiplicative(p);
	while (!p->has_error && (scene_parser_match(p, SCENE_TOK_PLUS) || scene_parser_match(p, SCENE_TOK_MINUS)))
	{
		const SceneToken op = p->previous;
		SceneExpr* right = scene_parse_multiplicative(p);
		if (p->has_error) { return NULL; }
		SceneExpr* bin = scene_make_expr(p, SCENE_EXPR_BINARY, op.line, op.col);
		bin->binary.op = op.kind;
		bin->binary.left = left;
		bin->binary.right = right;
		left = bin;
	}
	return left;
}

// ---- Statement Parsing ---- //

static SceneStmt* scene_make_stmt(SceneParser* p, SceneStmtKind kind, i32 line, i32 col)
{
	SceneStmt* s = (SceneStmt*)scene_arena_alloc(p->arena, sizeof(SceneStmt));
	s->kind = kind;
	s->line = line;
	s->col = col;
	return s;
}

static SceneStmt* scene_parse_stmt(SceneParser* p)
{
	if (p->has_error) { return NULL; }

	if (scene_parser_match(p, SCENE_TOK_KW_SCENE))
	{
		const i32 line = p->previous.line;
		const i32 col = p->previous.col;
		if (!scene_parser_expect(p, SCENE_TOK_LBRACE, "'{' after 'scene'")) { return NULL; }
		SceneField* fields = scene_parse_field_list(p);
		if (!scene_parser_expect(p, SCENE_TOK_RBRACE, "'}' after scene block")) { return NULL; }
		SceneStmt* s = scene_make_stmt(p, SCENE_STMT_SCENE, line, col);
		s->scene_block.fields = fields;
		return s;
	}

	if (scene_parser_match(p, SCENE_TOK_KW_LET))
	{
		const i32 line = p->previous.line;
		const i32 col = p->previous.col;
		if (!scene_parser_expect(p, SCENE_TOK_IDENT, "constant name after 'let'")) { return NULL; }
		const char* name = scene_arena_strndup(p->arena, p->previous.start, p->previous.length);
		if (!scene_parser_expect(p, SCENE_TOK_ASSIGN, "'=' after constant name")) { return NULL; }
		SceneExpr* value = scene_parse_expr(p);
		if (p->has_error) { return NULL; }
		scene_parser_match(p, SCENE_TOK_SEMI);
		SceneStmt* s = scene_make_stmt(p, SCENE_STMT_LET, line, col);
		s->let_stmt.name = name;
		s->let_stmt.value = value;
		return s;
	}

	if (scene_parser_match(p, SCENE_TOK_KW_CONSTRAINT))
	{
		const i32 line = p->previous.line;
		const i32 col = p->previous.col;
		if (!scene_parser_expect(p, SCENE_TOK_IDENT, "constraint type (distance, orientation, hinge, motor, cv)")) { return NULL; }
		const char* type_name = scene_arena_strndup(p->arena, p->previous.start, p->previous.length);
		if (!scene_parser_expect(p, SCENE_TOK_LBRACE, "'{' after constraint type")) { return NULL; }
		SceneField* fields = scene_parse_field_list(p);
		if (!scene_parser_expect(p, SCENE_TOK_RBRACE, "'}' after constraint block")) { return NULL; }
		SceneStmt* s = scene_make_stmt(p, SCENE_STMT_CONSTRAINT, line, col);
		s->constraint_stmt.type_name = type_name;
		s->constraint_stmt.fields = fields;
		return s;
	}

	const i32 line = p->current.line;
	const i32 col = p->current.col;
	SceneExpr* expr = scene_parse_expr(p);
	if (p->has_error) { return NULL; }
	scene_parser_match(p, SCENE_TOK_SEMI);
	SceneStmt* s = scene_make_stmt(p, SCENE_STMT_EXPR, line, col);
	s->expr_stmt.expr = expr;
	return s;
}

static bool scene_parse(const char* source, Arena* arena, SceneAst* out_ast, char* error_buf, size_t error_buf_size)
{
	assert(source && arena && out_ast);
	*out_ast = (SceneAst){0};
	if (error_buf && error_buf_size > 0) { error_buf[0] = '\0'; }

	SceneParser parser = {
		.source = source,
		.cursor = source,
		.line = 1,
		.col = 1,
		.arena = arena,
		.error_buf = error_buf,
		.error_buf_size = error_buf_size,
	};

	scene_parser_advance(&parser);

	SceneStmt* head = NULL;
	SceneStmt** tail = &head;
	while (!parser.has_error && !scene_parser_check(&parser, SCENE_TOK_EOF))
	{
		SceneStmt* stmt = scene_parse_stmt(&parser);
		if (parser.has_error) { break; }
		if (stmt)
		{
			*tail = stmt;
			tail = &stmt->next;
		}
	}

	if (parser.has_error) { return false; }
	out_ast->statements = head;
	return true;
}
