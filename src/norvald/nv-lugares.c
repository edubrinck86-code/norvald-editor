/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include <gio/gunixsocketaddress.h>
#include <json-glib/json-glib.h>

#include "nv-lugares.h"

typedef struct {
	char *texto, *aqui;
	int   pagina;
} Pedido;

static void
pedido_liberar (gpointer dado)
{
	Pedido *p = dado;

	g_free (p->texto);
	g_free (p->aqui);
	g_free (p);
}

static void
lugar_liberar (gpointer dado)
{
	NvLugar *l = dado;

	g_free (l->dado);
	g_free (l->nome);
	g_free (l->detalhe);
	g_free (l->caminho);
	g_free (l->grifo);
	g_free (l);
}

void
nv_lugares_liberar (NvLugares *l)
{
	g_ptr_array_unref (l->lugares);
	g_ptr_array_unref (l->sozinhos);
	g_ptr_array_unref (l->fora);
	g_free (l);
}

static const char *
texto_de (JsonObject *o, const char *chave)
{
	return json_object_get_string_member_with_default (o, chave, "");
}

static JsonArray *
lista_de (JsonObject *o, const char *chave)
{
	JsonNode *n = json_object_get_member (o, chave);

	return n && JSON_NODE_HOLDS_ARRAY (n) ? json_node_get_array (n) : NULL;
}

#define PARA_CADA_OBJETO(o, a) \
	for (guint o##_i = 0; (a) && o##_i < json_array_get_length (a); o##_i++) \
		for (JsonObject *o = JSON_NODE_HOLDS_OBJECT (json_array_get_element (a, o##_i)) ? json_array_get_object_element (a, o##_i) : NULL; o; o = NULL)

static char *
numa_linha (const char *texto)
{
	g_auto(GStrv) palavras = g_strsplit_set (texto, " \n\r\t\f", -1);
	GString *s = g_string_new (NULL);

	for (int i = 0; palavras[i]; i++)
		if (*palavras[i])
			g_string_append_printf (s, "%s%s", s->len ? " " : "", palavras[i]);
	return g_string_free (s, FALSE);
}

static const char *
nome_do_app (const char *app)
{
	static const struct { const char *app, *nome; } nomes[] = {
		{ "grifos", "Grifo" }, { "notas", "Nota" }, { "tarefas", "Tarefa" }, { "agenda", "Agenda" }, { "email", "E-mail" },
	};

	for (guint i = 0; i < G_N_ELEMENTS (nomes); i++)
		if (g_str_equal (app, nomes[i].app))
			return nomes[i].nome;
	return app;
}

static void
por_item (NvLugares *saida, const char *dado, JsonObject *o, const char *junto)
{
	const char *app = texto_de (o, "app"), *titulo = texto_de (o, "titulo");
	gboolean grifo = g_str_equal (app, "grifos");
	NvLugar *l;

	/* o grifo deste mesmo trecho não é outro lugar */
	if (grifo && *titulo) {
		g_autofree char *comeco = g_strdup (titulo);

		if (g_str_has_suffix (comeco, "…"))
			comeco[strlen (comeco) - strlen ("…")] = 0;
		if (g_str_has_prefix (junto, comeco))
			return;
	}
	l = g_new0 (NvLugar, 1);
	l->dado = g_strdup (dado);
	l->nome = g_strdup (*titulo ? titulo : "Sem título");
	l->detalhe = g_strdup (nome_do_app (app));
	l->grifo = grifo ? g_strdup (texto_de (o, "id")) : NULL;
	g_ptr_array_add (saida->lugares, l);
}

static void
por_documento (NvLugares *saida, const char *dado, JsonObject *o, const char *aqui, int pagina_aqui)
{
	JsonArray *paginas = lista_de (o, "paginas");
	const char *caminho = texto_de (o, "caminho");
	gboolean mesmo = aqui && g_str_equal (caminho, aqui);
	guint quantas = 0;
	int primeira = 0;
	NvLugar *l;

	for (guint i = 0; paginas && i < json_array_get_length (paginas); i++) {
		int p = (int) json_array_get_int_element (paginas, i);

		if (p < 1 || (mesmo && p == pagina_aqui))
			continue;
		if (!quantas++)
			primeira = p;
	}
	if (mesmo && !quantas)
		return;
	l = g_new0 (NvLugar, 1);
	l->dado = g_strdup (dado);
	l->nome = g_strdup (mesmo ? "Neste mesmo arquivo" : texto_de (o, "nome"));
	l->caminho = g_strdup (caminho);
	l->pagina = primeira;
	l->detalhe = !quantas ? g_strdup ("Documento")
	             : quantas == 1 ? g_strdup_printf ("Página %d", primeira)
	             : g_strdup_printf ("Página %d e mais %u", primeira, quantas - 1);
	g_ptr_array_add (saida->lugares, l);
}

NvLugares *
nv_lugares_ler (const char *corpo, const char *texto, const char *aqui, int pagina_aqui)
{
	g_autoptr(JsonParser) json = json_parser_new ();
	g_autofree char *junto = numa_linha (texto);
	JsonNode *raiz;
	JsonObject *tudo;
	NvLugares *saida;

	if (!corpo || !json_parser_load_from_data (json, corpo, -1, NULL))
		return NULL;
	raiz = json_parser_get_root (json);
	if (!raiz || !JSON_NODE_HOLDS_OBJECT (raiz))
		return NULL;
	tudo = json_node_get_object (raiz);
	if (!json_object_get_boolean_member_with_default (tudo, "ok", FALSE) || !json_object_has_member (tudo, "resultado") ||
	    !JSON_NODE_HOLDS_OBJECT (json_object_get_member (tudo, "resultado")))
		return NULL;
	tudo = json_object_get_object_member (tudo, "resultado");

	saida = g_new0 (NvLugares, 1);
	saida->lugares = g_ptr_array_new_with_free_func (lugar_liberar);
	saida->sozinhos = g_ptr_array_new_with_free_func (g_free);
	saida->fora = g_ptr_array_new_with_free_func (g_free);
	PARA_CADA_OBJETO (d, lista_de (tudo, "pelo_dado")) {
		const char *dado = texto_de (d, "dado");
		guint antes = saida->lugares->len;

		PARA_CADA_OBJETO (i, lista_de (d, "itens"))
			por_item (saida, dado, i, junto);
		PARA_CADA_OBJETO (x, lista_de (d, "documentos"))
			por_documento (saida, dado, x, aqui, pagina_aqui);
		if (saida->lugares->len == antes)
			g_ptr_array_add (saida->sozinhos, g_strdup (dado));
	}
	PARA_CADA_OBJETO (f, lista_de (tudo, "nao_procurados"))
		g_ptr_array_add (saida->fora, g_strdup (texto_de (f, "trabalho")));
	return saida;
}

static char *
perguntar (const char *texto, GCancellable *cancelar, GError **erro)
{
	g_autoptr(JsonBuilder) b = json_builder_new ();
	g_autoptr(JsonNode) no = NULL;
	g_autofree char *lugar = g_strdup (g_getenv ("NORVALD_APPS"));
	g_autofree char *linha = NULL;
	g_autoptr(GSocketAddress) onde = NULL;
	g_autoptr(GSocketClient) cliente = g_socket_client_new ();
	g_autoptr(GSocketConnection) c = NULL;
	g_autoptr(GDataInputStream) volta = NULL;

	if (!lugar)
		lugar = g_build_filename (g_get_user_runtime_dir (), "norvald", "apps.sock", NULL);
	json_builder_begin_object (b);
	json_builder_set_member_name (b, "pedir");
	json_builder_add_string_value (b, "procurar");
	json_builder_set_member_name (b, "texto");
	json_builder_add_string_value (b, texto);
	json_builder_end_object (b);
	no = json_builder_get_root (b);
	linha = json_to_string (no, FALSE);

	onde = g_unix_socket_address_new (lugar);
	g_socket_client_set_timeout (cliente, 20);
	c = g_socket_client_connect (cliente, G_SOCKET_CONNECTABLE (onde), cancelar, erro);
	if (!c || !g_output_stream_printf (g_io_stream_get_output_stream (G_IO_STREAM (c)), NULL, cancelar, erro, "%s\n", linha))
		return NULL;
	volta = g_data_input_stream_new (g_io_stream_get_input_stream (G_IO_STREAM (c)));
	return g_data_input_stream_read_line_utf8 (volta, NULL, cancelar, erro);
}

static void
em_segundo_plano (GTask *tarefa, gpointer origem, gpointer dado, GCancellable *cancelar)
{
	Pedido *p = dado;
	GError *erro = NULL;
	g_autofree char *corpo = perguntar (p->texto, cancelar, &erro);
	NvLugares *l;

	if (erro) {
		g_task_return_error (tarefa, erro);
		return;
	}
	l = nv_lugares_ler (corpo, p->texto, p->aqui, p->pagina);
	if (l)
		g_task_return_pointer (tarefa, l, (GDestroyNotify) nv_lugares_liberar);
	else
		g_task_return_new_error (tarefa, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "o motor não respondeu ao pedido");
}

void
nv_lugares_pedir (const char *texto, const char *aqui, int pagina_aqui,
                  GCancellable *cancelar, GAsyncReadyCallback pronto, gpointer dado)
{
	g_autoptr(GTask) tarefa = g_task_new (NULL, cancelar, pronto, dado);
	Pedido *p = g_new0 (Pedido, 1);

	p->texto = g_strdup (texto);
	p->aqui = g_strdup (aqui);
	p->pagina = pagina_aqui;
	g_task_set_task_data (tarefa, p, pedido_liberar);
	g_task_run_in_thread (tarefa, em_segundo_plano);
}

NvLugares *
nv_lugares_resposta (GAsyncResult *resultado, GError **erro)
{
	return g_task_propagate_pointer (G_TASK (resultado), erro);
}

void
nv_lugar_abrir (const NvLugar *l)
{
	g_autoptr(GPtrArray) a = g_ptr_array_new ();
	g_autofree char *pagina = g_strdup_printf ("%d", MAX (1, l->pagina));
	g_autofree char *minusculo = l->caminho ? g_ascii_strdown (l->caminho, -1) : NULL;
	g_autoptr(GError) erro = NULL;

	if (l->grifo) {
		g_ptr_array_add (a, "norvald-grifos");
		g_ptr_array_add (a, "--grifo");
		g_ptr_array_add (a, l->grifo);
	} else if (minusculo && g_str_has_suffix (minusculo, ".pdf")) {
		g_ptr_array_add (a, "norvald-leitor");
		g_ptr_array_add (a, "-i");
		g_ptr_array_add (a, pagina);
		g_ptr_array_add (a, "-l");
		g_ptr_array_add (a, l->dado);
		g_ptr_array_add (a, "--");
		g_ptr_array_add (a, l->caminho);
	} else if (l->caminho) {
		g_ptr_array_add (a, "xdg-open");
		g_ptr_array_add (a, l->caminho);
	} else {
		return;
	}
	g_ptr_array_add (a, NULL);
	if (!g_spawn_async (NULL, (char **) a->pdata, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
	                    NULL, NULL, NULL, &erro))
		g_warning ("lugar: %s", erro->message);
}
