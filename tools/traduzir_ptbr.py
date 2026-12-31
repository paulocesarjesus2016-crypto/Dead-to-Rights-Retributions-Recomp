#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Gerador do overlay de traducao PT-BR para Dead to Rights: Retribution Recomp.

O que faz:
  * le os pacotes .xen de game/Packages/us (somente leitura);
  * localiza as tabelas de strings dentro do primeiro stream comprimido (zlib);
  * traduz as strings unicas via Google Translate (translate_a/single) - ou Bing
    Translator (--backend bing, fallback quando o Google bloqueia) - em lotes de
    marcadores HTML, com cache em disco, mascara glifos especiais
    (U+E000..U+E0FF -> {G0}..) e remove U+200B;
  * modo total (padrao): aplica TODAS as traducoes elegiveis. As que cabem no slot
    UTF-16 original sao gravadas in-place; as que nao cabem vao para um novo pool
    de strings anexado ao fim do blob descompactado do stream 1, com f0/f1 dos
    registros atualizados para apontar para ele (realocacao), deduplicando por
    texto traduzido dentro de cada arquivo. O blob original fica intacto: apenas
    os cabecalhos dos registros traduzidos e o pool novo mudam;
  * recompacta apenas o stream 1 (zlib nivel 9), atualiza os tamanhos comprimido
    (0x140) e descompactado (0x144) no cabecalho e recalcula o padding de zeros
    para alinhar stream 2 e fim do arquivo a 16 bytes (como em todos os .xen
    originais), preservando o stream 2 byte a byte;
  * grava somente os .xen modificados em traducao_ptbr/Packages/us/ e um relatorio
    em traducao_ptbr/relatorio_ptbr.json. O diretorio game/ nunca e alterado.

Modos alternativos (para diagnostico):
  --in-place  in-place estrito: so aplica traducoes que cabem no slot original
              (as demais permanecem em ingles);
  --repack    experimental: repactua o pool de cada tabela dentro da mesma regiao
              para aplicar tambem traducoes maiores (nao validado em jogo).

Uso:
  python tools/traduzir_ptbr.py                 # traduz (rede) e gera o overlay total
  python tools/traduzir_ptbr.py --backend bing  # usa o Bing Translator como tradutor
  python tools/traduzir_ptbr.py --offline       # usa apenas o cache local
  python tools/traduzir_ptbr.py --dry-run       # so calcula estatisticas
  python tools/traduzir_ptbr.py --offline --in-place  # overlay in-place estrito
  python tools/traduzir_ptbr.py --offline --repack    # overlay experimental (repack)
  python tools/traduzir_ptbr.py --workers 1 --max-retries 3
"""

from __future__ import annotations

import argparse
import concurrent.futures
import html
import http.cookiejar
import json
import os
import re
import struct
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zlib
from collections import Counter

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)

BASE_PAT = b"\x00\x00\x00\x00\x00\x00\x04\x00"  # inicio do cabecalho da tabela
SIGN_PAT = b"\x00\x00\x00\x3c"                  # campo u32 = 0x3c em base+0x20
XEN_HEADER = 0x190
XEN_ALIGN = 16
OFF_COMP1, OFF_UNCOMP1 = 0x140, 0x144
OFF_UNCOMP2, OFF_COMP2 = 0x178, 0x188
API_URL = "https://translate.googleapis.com/translate_a/single"
BING_PAGE = "https://www.bing.com/translator"
BING_API = "https://www.bing.com/ttranslatev3?isVertical=1&IG={ig}&IID={iid}"
USER_AGENT = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
              "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36")
GLYPH_RE = re.compile("[\ue000-\ue0ff]")
TOKEN_RE = re.compile(r"\{\s*G(\d+)\s*\}")

# Traducoes manuais (override do cache) para menus, HUD, tutoriais e termos
# recorrentes. A chave e o texto mascarado devolvido por split_edges() (sem
# U+200B e sem espacos nas pontas); tanto chave quanto valor usam {G0}..{G255}
# para os glifos da area privada, como no cache. O modo total realoca qualquer
# traducao que nao caiba no slot original.
PT_MANUAIS = {
    "New Story": "Nova História",
    "Chapter Select": "Seleção de Capítulos",
    "Downloadable Content": "Conteúdo para Download",
    "Download Content": "Baixar Conteúdo",
    "Access downloadable content": "Acessar Conteúdo para Download",
    "Cancel load": "Cancelar carregamento",
    "Unable to load DTR: Retribution game save.": "Não foi possível carregar o save de DTR: Retribution.",
    "Checking for downloadable content. Please wait.": "Verificando conteúdo para download. Aguarde.",
    "Load successful.": "Jogo carregado com sucesso.",
    "No saved games present.": "Nenhum jogo salvo encontrado.",
    "Save cancelled.": "Salvamento cancelado.",
    "Unable to save DTR: Retribution game save.": "Não foi possível salvar o save de DTR: Retribution.",
    "Loading DTR: Retribution game save. Please wait.": "Carregando o save de DTR: Retribution. Aguarde.",
    "DTR: Retribution game saved.": "Save de DTR: Retribution salvo.",
    "Create DTR: Retribution game save?": "Criar save de DTR: Retribution?",
    "Are you sure you want to overwrite DTR: Retribution game save?": "Tem certeza de que deseja sobrescrever o save de DTR: Retribution?",
    "Checking hard disk. Please wait.": "Verificando disco. Aguarde.",
    "There is not enough free space to save the game. You need to create 800KB of space.": "Não há espaço livre suficiente para salvar o jogo. É preciso liberar 800KB de espaço.",
    "Proceeding will cancel the autosave feature. Are you sure you want to continue with the autosave disabled?": "Continuar cancelará o salvamento automático. Tem certeza de que deseja continuar com o salvamento automático desativado?",
    "This game uses an autosave feature. Do you wish to enable the autosave feature?": "Este jogo usa salvamento automático. Deseja ativar o salvamento automático?",
    "The save file appears to be damaged and cannot be loaded.\n Please use the Xbox Dashboard to delete the damaged save file.": "O arquivo de save parece estar corrompido e não pode ser carregado.\n Use o Painel do Xbox para excluir o arquivo de save corrompido.",
    "Camera Options": "Opções de Câmera",
    "Gameplay Options": "Opções de Jogo",
    "Audio / Video Options": "Opções de Áudio/Vídeo",
    "Audio/Video": "Áudio/Vídeo",
    "Settings": "Configurações",
    "Options": "Opções",
    "Controls": "Controles",
    "Game Description": "Descrição do Jogo",
    "New gallery items have been unlocked in the Extras menu.": "Novos itens foram desbloqueados no menu Extras.",
    "New gallery items unlocked": "Novos itens da galeria desbloqueados",
    "New Unlocked Item": "Novo Item Desbloqueado",
    "Trial Mode": "Modo Demo",
    "Trial Mode Enabled": "Modo Demo Ativado",
    "Trial Mode Disabled": "Modo Demo Desativado",
    "Resetting Menu System": "Reiniciando Sistema de Menu",
    "Start Game": "Iniciar Jogo",
    "Start Demo": "Iniciar Demo",
    "Start New": "Iniciar Novo Jogo",
    "Start / Stop Playback": "Iniciar / Parar Reprodução",
    "Continue": "Continuar",
    "Continue?": "Continuar?",
    "Continue Game": "Continuar Jogo",
    "Continue Anyway": "Continuar Mesmo Assim",
    "Continue without saving": "Continuar sem salvar",
    "Resume": "Retomar",
    "Resume Game": "Retomar Jogo",
    "Resume Saved Game": "Retomar Jogo Salvo",
    "Restart": "Reiniciar",
    "Retry": "Tentar Novamente",
    "Main Menu": "Menu Principal",
    "Return To Main Menu": "Voltar ao Menu Principal",
    "New Game": "Novo Jogo",
    "Exit Game": "Sair do Jogo",
    "Exit Game?": "Sair do Jogo?",
    "Exit": "Sair",
    "Quit": "Sair",
    "Save and Quit": "Salvar e Sair",
    "On": "Ligado",
    "Off": "Desligado",
    "Yes": "Sim",
    "No": "Não",
    "Cancel": "Cancelar",
    "Cancel Format": "Cancelar Formatação",
    "Confirm": "Confirmar",
    "Back": "Voltar",
    "Select": "Selecionar",
    "Reload Checkpoint": "Recarregar Ponto de Controle",
    "Checkpoint...": "Ponto de Controle...",
    "This will cause you to lose your progress since the last checkpoint. Are you sure?": "Isso fará você perder o progresso desde o último ponto de controle. Tem certeza?",
    "Checkpoint Saving!": "Salvando Ponto de Controle!",
    "Do you wish to perform checkpoint saves? You will lose any current checkpoint information.": "Deseja salvar nos pontos de controle? Você perderá as informações atuais dos pontos de controle.",
    "Yes, save checkpoints.": "Sim, salvar pontos de controle.",
    "No, continue without saving.": "Não, continuar sem salvar.",
    "Are you sure you wish to start a new game? Any current progress will be lost.": "Tem certeza de que deseja iniciar um novo jogo? Todo o progresso atual será perdido.",
    "Warning!": "Aviso!",
    "Important": "Importante",
    "Hint": "Dica",
    "Next Hint": "Próxima Dica",
    "All": "Todos",
    "Limited": "Limitado",
    "Essential": "Essencial",
    "Tutorial": "Tutorial",
    "Extras": "Extras",
    "Unlockables": "Desbloqueáveis",
    "Cheats": "Trapaças",
    "How To Play": "Como Jogar",
    "Press {G0} To Play": "Pressione {G0} para Jogar",
    "Press START": "Pressione START",
    "PRESS START": "PRESSIONE START",
    "Return To 'Press START'": "Voltar para 'Pressione START'",
    "A Volatile Games Production": "Uma produção da Volatile Games",
    "Evidence locker": "Sala de Provas",
    "Case files": "Arquivos de Casos",
    "Level Locked": "Nível Bloqueado",
    "Difficulty": "Dificuldade",
    "Difficulty (Not Available)": "Dificuldade (Indisponível)",
    "Select difficulty level:": "Selecione o nível de dificuldade:",
    "This level has not been completed": "Este nível ainda não foi concluído",
    "Incomplete": "Incompleto",
    "Complete": "Concluído",
    "Failed": "Falhou",
    "Loading": "Carregando",
    "Please wait...": "Por favor, aguarde...",
    "Loading, Please Wait...": "Carregando, por favor aguarde...",
    "GAME PAUSED": "JOGO PAUSADO",
    "Game Paused": "Jogo Pausado",
    "Paused": "Pausa",
    "Pause": "Pausa",
    "Settings Unavailable": "Configurações Indisponíveis",
    "Gamer Profile Changed": "Perfil de Jogador Alterado",
    "Gamer Profile Required": "Perfil de Jogador Necessário",
    "Only the host machine can change the game settings.": "Apenas a máquina anfitriã pode alterar as configurações do jogo.",
    "Only the host user can change the game settings": "Apenas o usuário anfitrião pode alterar as configurações do jogo",
    "Host Only": "Apenas Anfitrião",
    "Only the host user can start the game": "Apenas o usuário anfitrião pode iniciar o jogo",
    "Leave Session?": "Sair da Sessão?",
    "Leave Lobby?": "Sair do Lobby?",
    "Are you sure you want to exit the current game session?": "Tem certeza de que deseja sair da sessão de jogo atual?",
    "Are you sure you want to exit the multiplayer game lobby?": "Tem certeza de que deseja sair do lobby multijogador?",
    "Accept Invite?": "Aceitar Convite?",
    "Ignore Invite": "Ignorar Convite",
    "Cancel Request": "Cancelar Solicitação",
    "Return to Lobby": "Voltar ao Lobby",
    "Achievements": "Conquistas",
    "Achievement Awarded": "Conquista Concedida",
    "Achievement Strings": "Textos de Conquistas",
    "Unable to award achievement to {G0}%s{G1}": "Não foi possível conceder a conquista a {G0}%s{G1}",
    "Leaderboards": "Rankings",
    "Leaderboard": "Ranking",
    "Leaderboard 1": "Ranking 1",
    "Leaderboard 2": "Ranking 2",
    "Leaderboard Entries": "Entradas do Ranking",
    "Leaderboard Specific Strings": "Textos Específicos do Ranking",
    "Leaderboard Example Strings": "Textos de Exemplo do Ranking",
    "Change Leaderboard": "Alterar Ranking",
    "Rank": "Classificação",
    "Gamertag": "Nome de Jogador",
    "My Score": "Minha Pontuação",
    "Score": "Pontuação",
    "Games Played": "Jogos Jogados",
    "Friends": "Amigos",
    "Overall": "Geral",
    "Filter": "Filtro",
    "Unlock the full game to post your scores onto the Leaderboards": "Desbloqueie o jogo completo para publicar suas pontuações nos rankings",
    "Unlock Full Game": "Desbloquear Jogo Completo",
    "Full Game Required": "Jogo Completo Necessário",
    "Xbox LIVE Marketplace": "Marketplace do Xbox LIVE",
    "Visit Xbox LIVE Marketplace": "Visitar o Marketplace do Xbox LIVE",
    "Single Player Only": "Apenas Um Jogador",
    "Single Player": "Um Jogador",
    "Multiplayer": "Multijogador",
    "Local Multiplayer": "Multijogador Local",
    "Quick Match": "Partida Rápida",
    "Custom Match": "Partida Personalizada",
    "Create Match": "Criar Partida",
    "Ranked Match": "Partida Ranqueada",
    "Player Match": "Partida de Jogador",
    "Private Slots": "Vagas Privadas",
    "Set the number of Private Slots that only your invited friends can join": "Defina o número de vagas privadas que apenas seus amigos convidados podem ocupar",
    "Match Lobby": "Lobby da Partida",
    "Game Host": "Anfitrião do Jogo",
    "Waiting For Player...": "Aguardando Jogador...",
    "Press {G0} To Start The Match": "Pressione {G0} para Iniciar a Partida",
    "Only The Host Can Start The Match": "Apenas o Anfitrião Pode Iniciar a Partida",
    "Post Match Lobby": "Lobby Pós-Partida",
    "Available Matches": "Partidas Disponíveis",
    "Refreshing Match List.  Please Wait...": "Atualizando Lista de Partidas. Aguarde...",
    "Waiting For Match Name...": "Aguardando Nome da Partida...",
    "Waiting For The Host To Start The Game": "Aguardando o Anfitrião Iniciar o Jogo",
    "Local Multiplayer Lobby": "Lobby de Multijogador Local",
    "Press {G0} To Join": "Pressione {G0} para Entrar",
    "Show Friends List": "Mostrar Lista de Amigos",
    "Match Settings": "Configurações da Partida",
    "Gamer Card": "Cartão de Jogador",
    "Submit Gamer Review": "Enviar Avaliação do Jogador",
    "Toggle Ready": "Alternar Pronto",
    "Exit Lobby": "Sair do Lobby",
    "Refresh List": "Atualizar Lista",
    "Select Match": "Selecionar Partida",
    "Ready": "Pronto",
    "Ready?": "Pronto?",
    "Toggle": "Alternar",
    "Ignore": "Ignorar",
    "Audio Settings": "Configurações de Áudio",
    "Camera Settings": "Configurações de Câmera",
    "Alter Volume": "Alterar Volume",
    "Global Volume": "Volume Global",
    "SFX Volume": "Volume dos Efeitos Sonoros",
    "Music Volume": "Volume da Música",
    "Controller Disconnected": "Controle Desconectado",
    "Please reconnect controller": "Reconecte o controle",
    "Please reconnect controller {G0}%d{G1} to continue": "Reconecte o controle {G0}%d{G1} para continuar",
    "Controller Mapping 1": "Mapeamento do Controle 1",
    "Controller Mapping 2": "Mapeamento do Controle 2",
    "Controller Mapping 3": "Mapeamento do Controle 3",
    "Change Controls": "Alterar Controles",
    "Enable Camera": "Ativar Câmera",
    "Show Local Preview": "Mostrar Pré-visualização Local",
    "Generic Strings": "Textos Genéricos",
    "Arcade Load Strings": "Textos de Carregamento do Arcade",
    "Pause Specific Strings": "Textos Específicos de Pausa",
    "Menu Strings": "Textos de Menu",
    "Message Dialog Strings": "Textos de Diálogo",
    "Dialog Confirmation Strings": "Textos de Confirmação",
    "Controller Strings": "Textos de Controle",
    "Profile Strings": "Textos de Perfil",
    "Debug Strings": "Textos de Depuração",
    "Debug Menu": "Menu de Depuração",
    "Debug Menu Specific Strings": "Textos Específicos do Menu de Depuração",
    "Menu Online Lobby Strings": "Textos do Lobby Online",
    "Menu Button Strings": "Textos dos Botões de Menu",
    "Controller Mapping Strings": "Textos de Mapeamento do Controle",
    "Front End Specific Strings": "Textos Específicos do Menu Principal",
    "Game Upsell Strings": "Textos de Oferta do Jogo",
    "End Game Upsell Screen 1": "Tela de Oferta de Fim de Jogo 1",
    "End Game Upsell Screen 2": "Tela de Oferta de Fim de Jogo 2",
    "In Game Upsell Screen": "Tela de Oferta Durante o Jogo",
    "Single Player Upsell Screen": "Tela de Oferta para Um Jogador",
    "Multiplayer Upsell Screen": "Tela de Oferta para Multijogador",
    "Exit Game Upsell Screen": "Tela de Oferta de Saída do Jogo",
    "Game Load Hint 1": "Dica de Carregamento 1",
    "Game Load Hint 2": "Dica de Carregamento 2",
    "Game Load Hint 3": "Dica de Carregamento 3",
    "Game Load Hint 4": "Dica de Carregamento 4",
    "Game Load Hint 5": "Dica de Carregamento 5",
    "Game Load Hint 6": "Dica de Carregamento 6",
    "Game Load Hint 7": "Dica de Carregamento 7",
    "Select 1": "Selecionar 1",
    "Select 2": "Selecionar 2",
    "Select 3": "Selecionar 3",
    "Cancel 1": "Cancelar 1",
    "Cancel 2": "Cancelar 2",
    "Cancel 3": "Cancelar 3",
    "Alt. Select 1": "Selecionar Alternativo 1",
    "Alt. Select 2": "Selecionar Alternativo 2",
    "Alt. Select 3": "Selecionar Alternativo 3",
    "Alt. Cancel 1": "Cancelar Alternativo 1",
    "Alt. Cancel 2": "Cancelar Alternativo 2",
    "Alt. Cancel 3": "Cancelar Alternativo 3",
    "Left Move 1": "Mover para a Esquerda 1",
    "Left Move 2": "Mover para a Esquerda 2",
    "Left Move 3": "Mover para a Esquerda 3",
    "Right Move 1": "Mover para a Direita 1",
    "Right Move 2": "Mover para a Direita 2",
    "Right Move 3": "Mover para a Direita 3",
    "Start 1": "Iniciar 1",
    "Start 2": "Iniciar 2",
    "Start 3": "Iniciar 3",
    "Trigger 1": "Gatilho 1",
    "Trigger 2": "Gatilho 2",
    "Trigger 3": "Gatilho 3",
    "Pull either trigger to 'Take Down' grabbed enemies": "Puxe qualquer gatilho para 'Finalizar' inimigos agarrados",
    "Hold {G0} to sprint": "Segure {G0} para correr",
    "Hold {G0} to SPRINT": "Segure {G0} para CORRER",
    "Shadow only: {G0} Jump": "Só Shadow: {G0} Pular",
    "Search the hotel to find the stolen evidence!": "Procure no hotel as evidências roubadas!",
    "Run for cover!": "Corra para se proteger!",
    "Shadow Attack": "Ataque de Shadow",
    "{G0} Call Jack to Shadow": "{G0} Chamar Jack até Shadow",
    "{G0} Order Shadow to attack": "{G0} Ordenar que Shadow ataque",
    "{G0} '{G1} '{G2} Takedown stunned enemies": "{G0} '{G1} '{G2} Finalizar inimigos atordoados",
    "{G0} Swap between Jack and Shadow": "{G0} Alternar entre Jack e Shadow",
    "Swap to Shadow and find the generator!": "Troque para Shadow e encontre o gerador!",
    "Find a way for Shadow to get into the basement!": "Encontre uma maneira de Shadow entrar no porão!",
    "Find a way to get Shadow to the generator!": "Encontre uma maneira de levar Shadow até o gerador!",
    "Get Shadow to the generator!": "Leve Shadow até o gerador!",
    "Follow Shadow into the basement!": "Siga Shadow até o porão!",
    "Use Shadow to kill the marksman!": "Use Shadow para matar o atirador!",
    "Order Shadow to kill the marksman!": "Ordene que Shadow mate o atirador!",
    "{G0} Shadow Attack": "{G0} Ataque de Shadow",
    "{G0} Shadow Defend": "{G0} Defesa de Shadow",
    "{G0} Revive Shadow (when near him)": "{G0} Reviver Shadow (quando perto dele)",
    "When near Shadow press {G0} to revive him": "Quando estiver perto de Shadow, pressione {G0} para revivê-lo",
    "Don't leave Shadow behind!": "Não deixe Shadow para trás!",
    "Shadow Mission!": "Missão de Shadow!",
    "Shadow": "Shadow",
    "Shadow Commands": "Comandos de Shadow",
    "Shadow Commands / Change Weapon": "Comandos de Shadow / Trocar Arma",
    "Shadow Controls": "Controles de Shadow",
    "Command Shadow": "Comandar Shadow",
    "Shadow Tutorial Video": "Vídeo Tutorial de Shadow",
    "Shadow Kills Bonus:": "Bônus de Abates de Shadow:",
    "Shadow can be used to retrieve weapons.": "Shadow pode ser usado para buscar armas.",
    "Use Shadow to SCAN an area (Hold {G0} + {G1}) for threats and dropped weapons": "Use Shadow para ESCANEAR uma área (Segure {G0} + {G1}) em busca de ameaças e armas caídas",
    "Use Shadow to {G0}SCAN{G1} an area (Hold {G2} + {G3}) for threats and dropped weapons": "Use Shadow para {G0}ESCANEAR{G1} uma área (Segure {G2} + {G3}) em busca de ameaças e armas caídas",
    "GAC Tank Test": "Teste do Tanque GAC",
    "GAC TANK": "TANQUE GAC",
    "GAC DEAD-EYE": "ATIRADOR CERTEIRO GAC",
    "GAC SCOUT": "BATEDOR GAC",
    "GAC SQUAD LEADER": "LÍDER DE ESQUADRÃO GAC",
    "GAC SOLDIER": "SOLDADO GAC",
    "GAC ASSAULT": "GAC DE ASSALTO",
    "GAC HEAVY SUPPORT": "APOIO PESADO GAC",
    "UNION ENFORCER": "AGENTE DA UNIÃO",
    "UNION SNIPER": "ATIRADOR DE ELITE DA UNIÃO",
    "UNION SCOUT": "BATEDOR DA UNIÃO",
    "UNION SOLDIER": "SOLDADO DA UNIÃO",
    "UNION HEAVY SUPPORT": "APOIO PESADO DA UNIÃO",
    "TRIAD SCOUT": "BATEDOR DA TRÍADE",
    "TRIAD SOLDIER": "SOLDADO DA TRÍADE",
    "TEMPLE GUARD": "GUARDA DE TEMPLE",
    "TEMPLE GUARD ENFORCER": "AGENTE DA SEGURANÇA DE TEMPLE",
    "UNKNOWN": "DESCONHECIDO",
    "Grant City Triad": "Tríade de Grant City",
    "THE UNION": "A UNIÃO",
    "THE BLACK HAND": "A MÃO NEGRA",
    "GAC 'PREDATOR' PISTOL": "PISTOLA 'PREDATOR' GAC",
    "GAC BX4 BURST PISTOL": "PISTOLA DE RAJADAS BX4 GAC",
    "GAC SB3 RIOT SHOTGUN": "ESPINGARDA ANTIMOTIM SB3 GAC",
    "GAC .338 SNIPER RIFLE": "RIFLE DE FRANCO-ATIRADOR .338 GAC",
    "INC-196 FLASH GRENADE": "GRANADA DE ATORDOAMENTO INC-196",
    "GAC HMG DEFENSE TURRET": "TORRETA DE DEFESA HMG GAC",
    "BLACKPOWDER PISTOL": "PISTOLA BLACKPOWDER",
    "Silent Kill": "Abate Silencioso",
    "Gun Kills Bonus:": "Bônus por Abates com Arma:",
    "Melee Kills Bonus:": "Bônus por Abates Corpo a Corpo:",
    "Total Kill Bonus:": "Bônus Total de Abates:",
    "Kill Variation Bonus:": "Bônus de Variação de Abates:",
    "Takedown Bonus:": "Bônus por Finalização:",
    "Takedowns": "Finalizações",
    "Headshots": "Tiros na Cabeça",
    "Headshot Bonus:": "Bônus por Tiro na Cabeça:",
    "Counter Bonus:": "Bônus por Contra-ataque:",
    "Stealth Kill Bonus:": "Bônus por Abate Furtivo:",
    "Tag Team Bonus:": "Bônus de Trabalho em Dupla:",
    "Clear Time Bonus:": "Bônus por Tempo de Conclusão:",
    "Survival Bonus:": "Bônus de Sobrevivência:",
    "Difficulty Modifier:": "Modificador de Dificuldade:",
    "Difficulty Completed:": "Dificuldade Concluída:",
    "Rating Achieved:": "Avaliação Obtida:",
    "Badges Collected:": "Emblemas Coletados:",
    "Total Challenge Bonus:": "Bônus Total de Desafios:",
    "Total Style Bonus:": "Bônus Total de Estilo:",
    "{G0}RANK:{G1} BRONZE": "{G0}CLASSIFICAÇÃO:{G1} BRONZE",
    "{G0}RANK:{G1} SILVER": "{G0}CLASSIFICAÇÃO:{G1} PRATA",
    "{G0}RANK:{G1} GOLD": "{G0}CLASSIFICAÇÃO:{G1} OURO",
    "{G0}RANK:{G1} NONE": "{G0}CLASSIFICAÇÃO:{G1} NENHUM",
    "Cover": "Cobertura",
    "Focus Mode": "Modo Foco",
    "Clinch": "Agarrão",
    "{G0} + {G1} Clinch": "{G0} + {G1} Agarrão",
    "{G0} (from Clinch) Take Hostage": "{G0} (do Agarrão) Fazer Refém",
    "Use {G0} to command Shadow to FETCH a dropped weapon": "Use {G0} para comandar Shadow a PEGAR uma arma caída",
    "Use {G0} to command Shadow to MOVE to a position": "Use {G0} para comandar Shadow a MOVER até uma posição",
    "Use {G0} to command Shadow to move where you are looking.": "Use {G0} para comandar Shadow a se mover para onde você está olhando.",
    "Use {G0} to command Shadow to go to a position": "Use {G0} para comandar Shadow a ir até uma posição",
    "Use {G0} to call Shadow back": "Use {G0} para chamar Shadow de volta",
    "Use {G0} to CALL Shadow back to you": "Use {G0} para CHAMAR Shadow de volta",
    "Use {G0} to command Shadow to DEFEND you": "Use {G0} para comandar Shadow a DEFENDER você",
    "Use {G0} to command Shadow to ATTACK a target": "Use {G0} para comandar Shadow a ATACAR um alvo",
    "When targeting an enemy, use {G0} to command Shadow to ATTACK": "Ao mirar em um inimigo, use {G0} para comandar Shadow a ATACAR",
    "When targeting a dropped weapon, use {G0} to command Shadow to FETCH": "Ao mirar em uma arma caída, use {G0} para comandar Shadow a PEGAR",
    "Aim directly at the target, and use {G0} to command Shadow to attack": "Mire diretamente no alvo e use {G0} para comandar Shadow a atacar",
    "When aiming directly at a target, use {G0} to command Shadow to Attack.": "Ao mirar diretamente em um alvo, use {G0} para comandar Shadow a ATACAR.",
    "Target UNAWARE enemies for a SILENT KILL": "Mire em inimigos DESATENTOS para um ABATE SILENCIOSO",
    "Best Time:": "Melhor Tempo:",
    "High Score:": "Pontuação Máxima:",
    "Ranking:": "Classificação:",
    "Sneak": "Esgueirar",
    "Sneak (Hold)": "Esgueirar (Segurar)",
    "{G0} (Hold) Sneak": "{G0} (Segurar) Esgueirar",
    "Use Sneak {G0} for a short range bark": "Use Esgueirar {G0} para um latido de curto alcance",
    "{G0} (Hold) Move Silently": "{G0} (Segurar) Mover em Silêncio",
    "Perform Silent Kills": "Realizar Abates Silenciosos",
    "Bark": "Latido",
    "Drag": "Arrastar",
    "Drag Bodies": "Arrastar Corpos",
    "Bark/Growl (Hold)": "Latir/Rosnar (Segurar)",
    "Idle": "Ocioso",
    "Block / Dash / Counter": "Bloquear / Esquivar / Contra-atacar",
    "Dash": "Esquiva",
    "Aim (Hold)": "Mirar (Segurar)",
    "Sprint (Hold)": "Correr (Segurar)",
    "Attack/Savage": "Ataque/Selvagem",
    "{G0} Savage": "{G0} Selvagem",
    "{G0} (Hold) Sprint": "{G0} (Segurar) Correr",
    "{G0} Counter": "{G0} Contra-atacar",
    "{G0} (Hold) Charge Shock Rifle": "{G0} (Segurar) Carregar Rifle de Choque",
    "To Disarm a GAC - pummel him first!": "Para desarmar um GAC - esmurre-o primeiro!",
    "Hide bodies with DRAG {G0} to LOCATION enemies raising the alarm": "Esconda corpos com ARRASTAR {G0} para impedir que inimigos acionem o alarme",
    "To perform a SILENT KILL, attack an enemy without being seen or heard": "Para realizar um ABATE SILENCIOSO, ataque um inimigo sem ser visto ou ouvido",
    "To perform a SILENT KILL, approach an enemy without being seen or heard": "Para realizar um ABATE SILENCIOSO, aproxime-se de um inimigo sem ser visto ou ouvido",
    "Use BARK {G0} to lure an enemy toward you": "Use LATIDO {G0} para atrair um inimigo até você",
    "When close to a target, use {G0} to ATTACK": "Quando estiver perto de um alvo, use {G0} para ATACAR",
    "When close to a target, use {G0} to attack.": "Quando estiver perto de um alvo, use {G0} para atacar.",
    "Collect Focus": "Foco na Coleta",
    "Collectable Found.": "Colecionável Encontrado.",
    "{G0} Focus": "{G0} Foco",
    "{G0} Fast Attack": "{G0} Ataque Rápido",
    "{G0} Strong Attack": "{G0} Ataque Forte",
    "{G0} + {G1} Guard Break": "{G0} + {G1} Quebra de Guarda",
    "Retrieved": "Recuperado",
    "{G0} Lure Enemies": "{G0} Atrair Inimigos",
    "Quick chained attacks lead to Takedowns!": "Ataques encadeados rápidos levam a Finalizações!",
    "Use the D-PAD to command Shadow:\n[  D-PAD UP ]  Go / Attack\n[  D-PAD DOWN ]  Heel / Follow": "Use o D-PAD para comandar Shadow:\n[  D-PAD CIMA ]  Ir / Atacar\n[  D-PAD BAIXO ]  Seguir / Acompanhar",
    "[ Y ]  Light Strike\n[  B ]  Heavy Strike\n[ Y & B ]  Guard Break\n[  X ]  Block / Counter / Dash": "[ Y ]  Ataque Leve\n[  B ]  Ataque Pesado\n[ Y & B ]  Quebra de Guarda\n[  X ]  Bloquear / Contra-atacar / Esquivar",
    "Use Cover / (Hold) Sprint\n {G0}+{G1} Clinch\n {G2}+{G3} Guard Break": "Use Cobertura / (Segure) Correr\n {G0}+{G1} Agarrão\n {G2}+{G3} Quebra de Guarda",
    "Jack Controls": "Controles de Jack",
    "View Controls": "Ver Controles",
    "View Combos": "Ver Combinações",
    "Iron Mike": "Mike de Ferro",
    "Blunt Trauma": "Trauma Contuso",
    "By The Book": "Seguindo as Regras",
    "On The Ropes": "Nas Cordas",
    "Just One More Thing": "Só Mais Uma Coisa",
    "Worth Your Bolt": "Vale a Pena",
    "Barney Style": "Estilo Barney",
    "Brute Force": "Força Bruta",
    "Double Up": "Em Dobro",
    "One Man Army": "Exército de Um Homem",
    "Born To Fight": "Nascido para Lutar",
    "To Be Frank": "Para Ser Frank",
    "Plan of Attack": "Plano de Ataque",
    "High Tackle": "Placagem Alta",
    "Front Line": "Linha de Frente",
    "Reasonable Force": "Força Razoável",
    "Performing skilled moves fills the {G0}FOCUS BAR{G1}": "Movimentos habilidosos preenchem a {G0}BARRA DE FOCO{G1}",
    "Use {G0} to activate {G1}FOCUS MODE{G2}": "Use {G0} para ativar o {G1}MODO FOCO{G2}",
    "Quick chained attacks lead to {G0}TAKEDOWNS{G1}": "Ataques encadeados rápidos levam a {G0}FINALIZAÇÕES{G1}",
    "Press ({G0}) immediately after triggering a {G1}TAKEDOWN{G2} to force a {G3}WEAPON TAKEDOWN{G4}": "Pressione ({G0}) imediatamente após iniciar uma {G1}FINALIZAÇÃO{G2} para forçar uma {G3}FINALIZAÇÃO COM ARMA{G4}",
    "Enemy blocking? Use a {G0}GUARD BREAK{G1} ({G2}+{G3})": "Inimigo bloqueando? Use uma {G0}QUEBRA DE GUARDA{G1} ({G2}+{G3})",
    "Don't get surrounded - use {G0}DIRECTIONAL ATTACKS {G1}({G2} + {G3}/{G4}) to keep enemies at bay": "Não seja cercado - use {G0}ATAQUES DIRECIONAIS {G1}({G2} + {G3}/{G4}) para manter os inimigos afastados",
    "{G0}SPRINTING{G1} (hold {G2}) adds extra weight to a punch": "{G0}CORRIDA{G1} (segure {G2}) adiciona mais força ao soco",
    "Hold {G0} to {G1}SPRINT{G2} into {G3}COVER{G4}": "Segure {G0} para {G1}CORRER{G2} até a {G3}COBERTURA{G4}",
    "To vault over cover from {G0}SPRINT{G1} - tap {G2} just before you reach it": "Para saltar sobre a cobertura durante a {G0}CORRIDA{G1} - toque em {G2} pouco antes de alcançá-la",
    "Need a gun? Try a{G0} DISARM{G1} ({G2} when prompted)": "Precisa de uma arma? Tente um {G0}DESARME{G1} ({G2} quando solicitado)",
    "To {G0}DISARM{G1} a GAC - pummel him first!": "Para {G0}DESARMAR{G1} um GAC - esmurre-o primeiro!",
    "To choose a {G0}WEAPON TAKEDOWN{G1}, hit {G2} immediately after pressing the {G3} when the {G4} prompt appears": "Para escolher uma {G0}FINALIZAÇÃO COM ARMA{G1}, pressione {G2} imediatamente após pressionar {G3} quando o aviso {G4} aparecer",
    "A well timed {G0}BLOCK{G1} ({G2}) results in a {G3}COUNTER{G4}": "Um {G0}BLOQUEIO{G1} ({G2}) no momento certo resulta em um {G3}CONTRA-ATAQUE{G4}",
    "Use {G0}DASH{G1} ({G2} + {G3}) to blindside your enemy": "Use {G0}ESQUIVAR{G1} ({G2} + {G3}) para surpreender seu inimigo",
    "{G0}DASH FORWARD{G1} ({G2} + {G3}) to ram your enemy": "{G0}AVANÇAR{G1} ({G2} + {G3}) para acertar seu inimigo com um encontrão",
    "When you take a {G0}HOSTAGE{G1} ({G2} + {G3} , {G4}) enemies will back off and regroup": "Quando você fizer um {G0}REFÉM{G1} ({G2} + {G3}, {G4}), os inimigos recuarão e se reagruparão",
    "If you need cover in a hurry, {G0}CLINCH{G1} an enemy and take him {G2}HOSTAGE{G3} ({G4} + {G5}, then {G6})": "Se precisar de cobertura rapidamente, {G0}AGARRE{G1} um inimigo e faça dele um {G2}REFÉM{G3} ({G4} + {G5}, depois {G6})",
    "If you need more protection from your {G0}HOSTAGE{G1}, press {G2} to use him as {G3}COVER{G4}": "Se precisar de mais proteção do seu {G0}REFÉM{G1}, pressione {G2} para usá-lo como {G3}COBERTURA{G4}",
    "Enemies will break out of a {G0}CLINCH{G1} - unless you {G2}ATTACK{G3} them ({G4}/{G5})": "Inimigos escaparão de um {G0}AGARRÃO{G1} - a menos que você {G2}ATAQUE{G3} ({G4}/{G5})",
    "A {G0}CLINCHED{G1} enemy can't strike back": "Um inimigo {G0}AGARRADO{G1} não pode revidar",
    "When {G0}CLINCHING{G1} an enemy, use directional attacks to fend off other opponents ({G2} + {G3}/{G4})": "Quando {G0}AGARRAR{G1} um inimigo, use ataques direcionais para afastar outros oponentes ({G2} + {G3}/{G4})",
    "Use ({G0} + {G1}) to throw a {G2}CLINCHED{G3} enemy in any direction": "Use ({G0} + {G1}) para arremessar um inimigo {G2}AGARRADO{G3} em qualquer direção",
    "{G0}THROW{G1} ({G2}) heavier enemies into lighter crowds for maximum carnage!": "{G0}ARREMESSE{G1} ({G2}) inimigos mais pesados contra multidões mais leves para carnificina máxima!",
    "Combine {G0}FAST{G1} ({G2}) and {G3}STRONG ATTACKS{G4} ({G5}) with {G6}GUARD BREAKS{G7} ({G8}+{G9}) to create powerful {G10}COMBINAÇÕES{G11}": "Combine {G0}ATAQUES RÁPIDOS{G1} ({G2}) e {G3}ATAQUES FORTES{G4} ({G5}) com {G6}QUEBRAS DE GUARDA{G7} ({G8}+{G9}) para criar poderosos {G10}COMBINAÇÕES{G11}",
    "{G0}HEADSHOTS{G1}, {G2}TAKEDOWNS{G3}, {G4}DISARMS{G5} and {G6}COMBINAÇÕES{G7} all fill your {G8}FOCUS BAR{G9}": "{G0}TIROS NA CABEÇA{G1}, {G2}FINALIZAÇÕES{G3}, {G4}DESARMES{G5} e {G6}COMBINAÇÕES{G7} preenchem a sua {G8}BARRA DE FOCO{G9}",
    "Work with {G0}SHADOW{G1} to {G2}TAG-TEAM{G3} tough enemies": "Trabalhe com {G0}SHADOW{G1} para {G2}ATACAR EM DUPLA{G3} inimigos difíceis",
    "If an enemy is looking the other way, send in {G0}SHADOW{G1} for a {G2}SILENT TAKEDOWN{G3} ({G4})": "Se um inimigo estiver olhando para o outro lado, envie {G0}SHADOW{G1} para uma {G2}FINALIZAÇÃO SILENCIOSA{G3} ({G4})",
    "{G0}FLASH{G1} or {G2}SMOKE GRENADES{G3} obscure enemy vision - and an enemy that can't see {G4}SHADOW{G5} is a doggie treat": "{G0}GRANADAS DE LUZ{G1} ou {G2}GRANADAS DE FUMAÇA{G3} obscurecem a visão do inimigo - e um inimigo que não consegue ver {G4}SHADOW{G5} é um petisco canino",
    "When {G0}SNEAKING{G1} ({G2}) Shadow can sense an enemy's {G3}HEARTBEAT{G4}": "Quando {G0}EM FURTIVIDADE{G1} ({G2}), Shadow pode sentir o {G3}BATIMENTO CARDÍACO{G4} de um inimigo",
    "Use {G0}SNEAK{G1} ({G2}) to attack silently - just make sure nobody sees you": "Use {G0}FURTIVIDADE{G1} ({G2}) para atacar em silêncio - apenas certifique-se de que ninguém o veja",
    "A well timed {G0}BLOCK{G1} ({G2}) can {G3}COUNTER{G4} any attack": "Um {G0}BLOQUEIO{G1} ({G2}) no momento certo pode {G3}CONTRA-ATACAR{G4} qualquer ataque",
    "When his health is low, try {G0}CLINCHING{G1} ({G2}+{G3}) Tseng when he is vulnerable": "Quando a saúde dele estiver baixa, tente {G0}AGARRAR{G1} ({G2}+{G3}) Tseng quando ele estiver vulnerável",
    "A {G0}BLOCK{G1} ({G2}) is no defense against a {G3}BLADE{G4}": "Um {G0}BLOQUEIO{G1} ({G2}) não é defesa contra uma {G3}LÂMINA{G4}",
    "GAC Gunships use {G0}SENSORS{G1} to track movement": "Os helicópteros de ataque GAC usam {G0}SENSORES{G1} para rastrear movimentos",
    "{G0}COUNTERS{G1} are most effective against {G2}GUARD BREAKS{G3}": "{G0}CONTRA-ATAQUES{G1} são mais eficazes contra {G2}QUEBRAS DE GUARDA{G3}",
    "When an enemy winds up for a {G0}GUARD BREAK{G1}, hit ({G2}) to {G3}COUNTER{G4}": "Quando um inimigo se preparar para uma {G0}QUEBRA DE GUARDA{G1}, pressione ({G2}) para {G3}CONTRA-ATACAR{G4}",
    "{G0}GUARD BREAKS{G1} cannot be blocked": "{G0}QUEBRAS DE GUARDA{G1} não podem ser bloqueadas",
    "Jack takes less damage in {G0}FOCUS MODE{G1}": "Jack sofre menos dano no {G0}MODO FOCO{G1}",
    "Capitalize on {G0}COUNTERS{G1} with quick follow-up strikes": "Aproveite os {G0}CONTRA-ATAQUES{G1} com golpes rápidos de sequência",
    "{G0}FOCUS MODE{G1} makes {G2}COUNTERS{G3} easier to perform": "{G0}MODO FOCO{G1} facilita a execução de {G2}CONTRA-ATAQUES{G3}",
    "Use {G0}BLOCK{G1} or {G2}DASH{G3} to cancel a {G4}COMBO{G5}": "Use {G0}BLOQUEIO{G1} ou {G2}ESQUIVA{G3} para cancelar um {G4}COMBO{G5}",
    "Enemies will attempt a {G0}GUARD BREAK{G1} if Jack {G2}BLOCKS{G3} for too long": "Inimigos tentarão uma {G0}QUEBRA DE GUARDA{G1} se Jack {G2}BLOQUEAR{G3} por muito tempo",
    "Enemies are more vulnerable to {G0}CLINCH{G1}, {G2}SHADOW{G3} and {G4}GUNS{G5} when {G6}BLOCKING{G7} or {G8}COUNTERING{G9}": "Inimigos são mais vulneráveis a {G0}AGARRÃO{G1}, {G2}SHADOW{G3} e {G4}ARMAS{G5} quando {G6}BLOQUEANDO{G7} ou {G8}CONTRA-ATACANDO{G9}",
    "When {G0}SNEAKING{G1} ({G2}) Shadow's {G3}BARK{G4} has a shorter range": "Quando {G0}EM FURTIVIDADE{G1} ({G2}), o {G3}LATIDO{G4} de Shadow tem um alcance menor",
    "Jack automatically targets an enemy's head after a {G0}DISARM{G1} - time it right for a {G2}HEADSHOT!{G3}": "Jack mira automaticamente na cabeça do inimigo após um {G0}DESARME{G1} - acerte o momento para um {G2}TIRO NA CABEÇA!{G3}",
    "Use the {G0} button to bring up the last {G1}MISSION OBJECTIVE{G2} and display the {G3}COMPASS{G4} marker.": "Use o botão {G0} para exibir o último {G1}OBJETIVO DA MISSÃO{G2} e mostrar o marcador da {G3}BÚSSOLA{G4}.",
    "If you're under fire and need a {G0}WEAPON{G1}, get {G2}SHADOW{G3} to {G4}FETCH{G5} ({G6}) one": "Se você estiver sob fogo e precisar de uma {G0}ARMA{G1}, peça a {G2}SHADOW{G3} para {G4}PEGAR{G5} ({G6}) uma",
    "If you're surrounded, call {G0}SHADOW{G1} ({G2}) to back you up": "Se você estiver cercado, chame {G0}SHADOW{G1} ({G2}) para te apoiar",
    "Use {G0}SHADOW{G1} to flush enemies from cover": "Use {G0}SHADOW{G1} para tirar inimigos da cobertura",
    "Use {G0}SPRINT{G1} ({G2}) to bowl an enemy over - then finish him with ({G3})": "Use {G0}CORRIDA{G1} ({G2}) para derrubar um inimigo - depois finalize-o com ({G3})",
    "If a {G0}HOSTAGE{G1} starts to struggle, a swift strike brings him back under control": "Se um {G0}REFÉM{G1} começar a se debater, um golpe rápido o traz de volta ao controle",
    "Not all enemies can be taken {G0}HOSTAGE{G1} - choose your targets wisely": "Nem todos os inimigos podem ser feitos {G0}REFÉNS{G1} - escolha bem seus alvos",
    "Listen out for Shadow's {G0}BARK{G1}, he may be trying to show you something": "Fique atento ao {G0}LATIDO{G1} de Shadow, ele pode estar tentando mostrar algo a você",
    "Use {G0}BARK{G1} ({G2}) to lure an enemy toward you... then get behind him": "Use {G0}LATIDO{G1} ({G2}) para atrair um inimigo até você... depois fique atrás dele",
    "If you get spotted, use SPRINT to escape, or find somewhere to hide!": "Se você for visto, use CORRIDA para escapar ou encontre um lugar para se esconder!",
    "Use {G0} to activate Focus Mode!": "Use {G0} para ativar o Modo Foco!",
    "Only Jack can open doors!": "Só Jack pode abrir portas!",
    "Enemies can trigger {G0}PROXIMITY MINES{G1}": "Inimigos podem acionar {G0}MINAS DE PROXIMIDADE{G1}",
    "Hold {G0} to Sprint. You will automatically enter cover if you sprint into a cover object.": "Segure {G0} para Correr. Você entrará automaticamente em cobertura se correr contra um objeto de cobertura.",
    "Kill all the Triads": "Mate todas as Tríades",
    "Enter Temple Tower": "Entre na Torre Temple",
    "Locate The Hostage Takers": "Localize os sequestradores",
    "Rescue The Hostages": "Resgate os reféns",
    "Follow Riggs' trail": "Siga o rastro de Riggs",
    "Follow the troops to the barracks undetected": "Siga as tropas até o quartel sem ser detectado",
    "Infiltrate the GAC Alpha Base!": "Infiltre a Base Alpha GAC!",
    "Get into the GAC Alpha Base without drawing attention to Jack!": "Entre na Base Alpha GAC sem chamar atenção para Jack!",
    "Attack the GAC Alpha Base!": "Ataque a Base Alpha GAC!",
    "Investigate Chinatown": "Investigar Chinatown",
    "Tseng is somewhere within Chinatown. Find him.": "Tseng está em algum lugar em Chinatown. Encontre-o.",
    "Search Dock 765!": "Procure no Cais 765!",
    "Search Dock 765": "Procurar no Cais 765",
    "Explore dock 765": "Explorar o Cais 765",
    "Temple is behind everything... bring him to justice!": "Temple está por trás de tudo... leve-o à justiça!",
    "Mayhem At Temple Tower": "Caos na Torre Temple",
    "After the events at Temple Tower, Frank gives his son some much-needed moral support.": "Após os acontecimentos na Torre Temple, Frank dá ao filho o apoio moral necessário.",
    "Arrest Julian Temple!": "Prenda Julian Temple!",
    "Find Julian Temple": "Encontrar Julian Temple",
    "Get Temple out of Temple Tower": "Tire Temple da Torre Temple",
    "Put Temple in jail": "Prenda Temple",
    "Level 3 Train Cutscene": "Cena do Trem do Nível 3",
    "Complete 'Strikebreaker' to unlock this Gallery": "Conclua 'Quebra-Greves' para desbloquear esta Galeria",
    "Complete 'Shadowboxing' to unlock this Gallery": "Conclua 'Boxe com Shadow' para desbloquear esta Galeria",
    "Complete 'Off the Rails' to unlock this Gallery": "Conclua 'Fora dos Trilhos' para desbloquear esta Galeria",
    "Complete 'End of the Line' to unlock this Gallery": "Conclua 'Fim da Linha' para desbloquear esta Galeria",
    "Complete 'Seven Six Five' to unlock this Gallery": "Conclua 'Sete Seis Cinco' para desbloquear esta Galeria",
    "Complete 'Urban Renewal' to unlock this Gallery": "Conclua 'Renovação Urbana' para desbloquear esta Galeria",
    "Complete 'Frame Story' to unlock this Gallery": "Conclua 'História Moldura' para desbloquear esta Galeria",
    "Complete 'Atonement' to unlock this Gallery": "Conclua 'Expiação' para desbloquear esta Galeria",
    "Complete 'The Old-Fashioned Way' to unlock this Gallery": "Conclua 'O Jeito Antigo' para desbloquear esta Galeria",
    "Complete 'Retribution' to unlock this Gallery": "Conclua 'Retribuição' para desbloquear esta Galeria",
}

# ---------------------------------------------------------------------------------------------
# .xen: leitura, deteccao de tabelas e reconstrucao
# ---------------------------------------------------------------------------------------------


class XenError(Exception):
    pass


def _decompress_stream(raw: bytes, off: int, comp_len: int, uncomp_len: int) -> bytes:
    d = zlib.decompressobj()
    try:
        out = d.decompress(raw[off:off + comp_len]) + d.flush()
    except zlib.error as exc:
        raise XenError(f"stream em {off:#x} invalido: {exc}") from exc
    if len(out) != uncomp_len or d.unused_data:
        raise XenError(
            f"stream em {off:#x}: comp={comp_len} uncomp={uncomp_len} "
            f"obtido={len(out)} unused={len(d.unused_data)}")
    return out


def parse_xen(raw: bytes) -> dict:
    """Devolve {header, streams:[{off, comp_len, uncomp_len, blob}]}."""
    if len(raw) < XEN_HEADER:
        raise XenError("arquivo menor que o cabecalho 0x190")
    comp1, uncomp1 = struct.unpack_from(">II", raw, OFF_COMP1)
    if comp1 == 0 or XEN_HEADER + comp1 > len(raw):
        raise XenError("tamanho comprimido do stream 1 invalido")
    streams = [{
        "off": XEN_HEADER,
        "comp_len": comp1,
        "uncomp_len": uncomp1,
        "blob": _decompress_stream(raw, XEN_HEADER, comp1, uncomp1),
    }]
    comp2 = struct.unpack_from(">I", raw, OFF_COMP2)[0]
    uncomp2 = struct.unpack_from(">I", raw, OFF_UNCOMP2)[0]
    if comp2:
        pos = XEN_HEADER + comp1
        while pos < len(raw) and raw[pos] == 0:
            pos += 1
        if pos + comp2 > len(raw):
            raise XenError("stream 2 fora dos limites do arquivo")
        streams.append({
            "off": pos,
            "comp_len": comp2,
            "uncomp_len": uncomp2,
            "blob": _decompress_stream(raw, pos, comp2, uncomp2),
        })
    return {"header": raw[:XEN_HEADER], "streams": streams}


def _align16(n: int) -> int:
    return (n + XEN_ALIGN - 1) & ~(XEN_ALIGN - 1)


def rebuild_xen(raw: bytes, parsed: dict, new_blob: bytes) -> bytes:
    """Recompacta o stream 1 e realinha o padding a 16 bytes.

    Todos os .xen originais tem o inicio do stream 2 em align16(0x190 + comp1) e o
    fim do arquivo em align16(fim do ultimo stream), com zeros no padding. O loader
    depende desse alinhamento; preservar o padding antigo quando comp1 muda desloca
    o stream 2 e quebra a leitura. O stream 2 e preservado byte a byte (os bytes
    comprimidos originais sao copiados sem recompressao).

    O stream 1 pode mudar de tamanho (o modo total anexa um novo pool de strings ao
    fim do blob descompactado): o cabecalho e atualizado em OFF_COMP1 (tamanho
    comprimido) e OFF_UNCOMP1 (tamanho descompactado).
    """
    comp1 = zlib.compress(new_blob, 9)
    header = bytearray(parsed["header"])
    struct.pack_into(">I", header, OFF_COMP1, len(comp1))
    struct.pack_into(">I", header, OFF_UNCOMP1, len(new_blob))
    out = bytearray(header)
    out += comp1
    out += b"\x00" * (_align16(len(out)) - len(out))
    if len(parsed["streams"]) > 1:
        s2 = parsed["streams"][1]
        out += raw[s2["off"]:s2["off"] + s2["comp_len"]]
        out += b"\x00" * (_align16(len(out)) - len(out))
    # Sem stream 2 a cauda original e apenas o padding de zeros ate o proximo
    # multiplo de 16; o novo padding ja foi acrescentado acima.
    if len(out) % XEN_ALIGN != 0:
        raise XenError("arquivo reconstruido nao ficou alinhado a 16 bytes")
    out = bytes(out)
    # sanity check: o arquivo reconstruido precisa ser lido de volta
    check = parse_xen(out)
    if len(check["streams"]) != len(parsed["streams"]):
        raise XenError("reconstrucao alterou a quantidade de streams")
    if check["streams"][0]["blob"] != new_blob:
        raise XenError("roundtrip do stream 1 divergiu")
    for old_s, new_s in zip(parsed["streams"][1:], check["streams"][1:]):
        if old_s["blob"] != new_s["blob"]:
            raise XenError("roundtrip do stream 2 divergiu")
        if raw[old_s["off"]:old_s["off"] + old_s["comp_len"]] != \
                out[new_s["off"]:new_s["off"] + new_s["comp_len"]]:
            raise XenError("stream 2 comprimido nao foi preservado byte a byte")
    return out


def _text_ok(txt: str) -> bool:
    for ch in txt:
        o = ord(ch)
        if o < 0x20 and ch not in "\n\r\t":
            return False
        if 0xD800 <= o <= 0xDFFF:
            return False
    return True


def read_record(blob: bytes, base: int, pos: int):
    f0, f1, f2, f3, f4, f5 = struct.unpack_from(">6I", blob, pos)
    if f1 > 4096:
        return None
    sp = base + f0
    end = sp + 2 * (f1 + 1)
    if f0 > len(blob) or end > len(blob):
        return None
    if f1:
        if blob[end - 2:end] != b"\x00\x00":
            return None
        try:
            txt = blob[sp:end - 2].decode("utf-16-be")
        except UnicodeDecodeError:
            return None
        if not _text_ok(txt):
            return None
    else:
        if blob[sp:sp + 2] != b"\x00\x00":
            return None
        txt = ""
    return {"pos": pos, "f0": f0, "len": f1, "hash": f3, "f5": f5,
            "sp": sp, "end": end, "text": txt}


def detect_tables(blob: bytes) -> list:
    """Cada tabela tem cabecalho de 0x28 bytes em 'base': u32@base+0x24 = ultimo indice,
    seguido de (indice+1) registros de 24 bytes a partir de base+0x28."""
    tables = []
    n = len(blob)
    i = 0
    while True:
        base = blob.find(BASE_PAT, i)
        if base < 0:
            break
        i = base + 1
        if base + 0x28 > n or blob[base + 0x20:base + 0x24] != SIGN_PAT:
            continue
        last_idx = struct.unpack_from(">I", blob, base + 0x24)[0]
        count = last_idx + 1
        if count < 3 or base + 0x28 + 24 * count > n:
            continue
        recs = []
        for k in range(count):
            rec = read_record(blob, base, base + 0x28 + 24 * k)
            if rec is None:
                recs = None
                break
            recs.append(rec)
        if recs is None:
            continue
        if sum(1 for r in recs if r["len"] > 0) < 2:
            continue
        tables.append({"base": base, "start": base + 0x28, "count": count, "records": recs})
    return tables


# ---------------------------------------------------------------------------------------------
# Texto: mascaramento, heuristicas e validacao
# ---------------------------------------------------------------------------------------------


def mask_source(src: str) -> str:
    """Remove U+200B e troca glifos da area privada U+E000..U+E0FF por {G0}..{G255}."""
    t = src.replace("\u200b", "")
    return GLYPH_RE.sub(lambda m: "{G%d}" % (ord(m.group(0)) - 0xE000), t)


def split_edges(src: str):
    """Separa espacos nas pontas (sem contar U+200B) do miolo mascarado."""
    clean = src.replace("\u200b", "")
    stripped_l = clean.lstrip(" \t\r\n")
    lead = clean[:len(clean) - len(stripped_l)]
    stripped_r = clean.rstrip(" \t\r\n")
    trail = clean[len(stripped_r):]
    return lead, mask_source(src).strip(), trail


def skip_reason(src: str):
    clean = src.replace("\u200b", "").strip()
    if not clean:
        return "vazia"
    if not re.search(r"[A-Za-z]", clean):
        return "sem_letras"
    if "{" in src or "}" in src:
        return "chaves_literais"
    if re.fullmatch(r"[a-z0-9]+(?:[_.][a-z0-9]+)+", clean):
        return "identificador"
    if re.fullmatch(r"(?:%[0-9.\-+]*[sdfuxX]|[\s\W_])+", clean):
        return "formato"
    return None


def utf16_len(s: str) -> int:
    return len(s.encode("utf-16-be")) // 2


def decode_translation(pt_raw: str, src_glyphs: list):
    """Limpa a saida do tradutor e devolve (texto, glifos_usados) ou (None, motivo)."""
    t = pt_raw.replace("\u200b", "").replace("\u00a0", " ")
    t = t.replace("\r", "")
    used = []

    def rep(m):
        gi = int(m.group(1))
        used.append(gi)
        return chr(0xE000 + gi)

    t = TOKEN_RE.sub(rep, t)
    if "{" in t or "}" in t:
        return None, "glifos_divergentes"
    if sorted(used) != sorted(src_glyphs):
        return None, "glifos_divergentes"
    t = re.sub(r"[ \t]{2,}", " ", t).strip()
    return t, None


def build_verdicts(unique: list, cache: dict) -> tuple:
    """Decide, por string unica, se a traducao pode ser aplicada in-place."""
    verdicts = {}
    stats = Counter()
    for src in unique:
        reason = skip_reason(src)
        if reason:
            stats["ignorada_" + reason] += 1
            continue
        stats["elegivel"] += 1
        lead, key, trail = split_edges(src)
        if not key:
            stats["ignorada_vazia"] += 1
            continue
        pt_raw = PT_MANUAIS.get(key)
        if pt_raw is None:
            entry = cache.get(key)
            if not isinstance(entry, dict) or not isinstance(entry.get("pt"), str) or not entry["pt"]:
                verdicts[src] = ("sem_traducao", None)
                stats["sem_traducao"] += 1
                continue
            pt_raw = entry["pt"]
        src_glyphs = [ord(ch) - 0xE000 for ch in src if 0xE000 <= ord(ch) <= 0xE0FF]
        body, err = decode_translation(pt_raw, src_glyphs)
        if err:
            verdicts[src] = (err, None)
            stats[err] += 1
            continue
        final = lead + body + trail
        if final == src:
            verdicts[src] = ("igual", None)
            stats["igual"] += 1
            continue
        if utf16_len(final) > utf16_len(src):
            verdicts[src] = ("nao_cabe", final)
            stats["nao_cabe"] += 1
            continue
        verdicts[src] = ("ok", final)
        stats["cabe"] += 1
    return verdicts, stats


# ---------------------------------------------------------------------------------------------
# Traducao online + cache
# ---------------------------------------------------------------------------------------------


def load_cache(path: str) -> dict:
    try:
        with open(path, "r", encoding="utf-8") as fh:
            data = json.load(fh)
        if isinstance(data, dict):
            return data
    except (OSError, ValueError):
        pass
    return {}


def save_cache(path: str, cache: dict) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(cache, fh, ensure_ascii=False)
    os.replace(tmp, path)


def _post_translate(params: list, timeout: float):
    data = urllib.parse.urlencode(params).encode("utf-8")
    req = urllib.request.Request(API_URL, data=data, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def fetch_translation(text: str, timeout: float) -> str:
    payload = _post_translate(
        [("client", "gtx"), ("sl", "en"), ("tl", "pt-BR"), ("dt", "t"), ("q", text)], timeout)
    out = "".join(seg[0] for seg in payload[0] if seg and seg[0])
    if not out.strip():
        raise ValueError("resposta vazia do tradutor")
    return out


def build_batch_query(texts: list) -> str:
    return "".join('<a i="%d">%s</a>' % (i, html.escape(t, quote=False))
                   for i, t in enumerate(texts))


def parse_batch_html(full: str, count: int) -> list:
    """Extrai as `count` traducoes de uma resposta HTML com marcadores <a i="N">.</a>."""
    pairs = re.findall(r'<a i="(\d+)">(.*?)</a>', full, flags=re.S)
    leftover = re.sub(r'<a i="\d+">.*?</a>', "", full, flags=re.S).strip()
    if leftover or len(pairs) != count:
        raise ValueError("lote html fora do formato esperado")
    out = {}
    for idx_s, content in pairs:
        idx = int(idx_s)
        if idx in out or not 0 <= idx < count:
            raise ValueError("lote html com indices duplicados/fora do range")
        out[idx] = html.unescape(content)
    return [out[i] for i in range(count)]


def fetch_batch(texts: list, timeout: float) -> list:
    """Traduz varias strings numa requisicao usando marcadores HTML <a i="N">...</a>."""
    payload = _post_translate(
        [("client", "gtx"), ("sl", "en"), ("tl", "pt-BR"), ("dt", "t"),
         ("format", "html"), ("q", build_batch_query(texts))], timeout)
    full = "".join(seg[0] for seg in payload[0] if seg and seg[0])
    return parse_batch_html(full, len(texts))


class BingSessionError(Exception):
    """Sessao/token do Bing expirou ou a pagina mudou; a sessao e renovada."""


class BingBackend:
    """Backend alternativo via endpoint publico do Bing Translator (ttranslatev3).

    Usado como fallback quando o Google Translate bloqueia (HTTP 429). Traduz para
    'pt' (portugues) em vez de 'pt-BR'; cada thread mantem a propria sessao
    (cookies + token da pagina /translator), renovada a cada 30 min ou quando o
    Bing responde com statusCode de erro.
    """

    name = "bing"

    def __init__(self, page_url: str = BING_PAGE):
        self.page_url = page_url
        self._local = threading.local()

    def _session(self, timeout: float) -> dict:
        sess = getattr(self._local, "sess", None)
        if sess is not None and time.time() - sess["ts"] < 1800:
            return sess
        cj = http.cookiejar.CookieJar()
        opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cj))
        opener.addheaders = [("User-Agent", USER_AGENT),
                             ("Accept-Language", "en-US,en;q=0.9")]
        page = opener.open(self.page_url, timeout=timeout).read().decode("utf-8", "replace")
        m_ig = re.search(r'IG:"([^"]+)"', page)
        m_iid = re.search(r'data-iid="(translator\.\d+)"', page)
        m_ap = re.search(r'params_AbusePreventionHelper\s*=\s*\[(\d+),"([^"]+)",(\d+)\]', page)
        if not (m_ig and m_iid and m_ap):
            raise BingSessionError("pagina do Bing sem os parametros esperados")
        sess = {"opener": opener, "ig": m_ig.group(1), "iid": m_iid.group(1),
                "key": m_ap.group(1), "token": m_ap.group(2), "ts": time.time()}
        self._local.sess = sess
        return sess

    def _request(self, text: str, timeout: float) -> str:
        sess = self._session(timeout)
        url = BING_API.format(ig=urllib.parse.quote(sess["ig"], safe=""),
                              iid=urllib.parse.quote(sess["iid"], safe=""))
        data = urllib.parse.urlencode([
            ("fromLang", "en"), ("to", "pt"),
            ("tryFetchingGenderDebiasedTranslations", "true"),
            ("text", text), ("token", sess["token"]), ("key", sess["key"]),
        ]).encode("utf-8")
        req = urllib.request.Request(url, data=data, headers={
            "Content-Type": "application/x-www-form-urlencoded",
            "Referer": self.page_url, "Origin": "https://www.bing.com",
            "User-Agent": USER_AGENT})
        try:
            with sess["opener"].open(req, timeout=timeout) as resp:
                payload = json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            if exc.code in (400, 401, 403):
                self._local.sess = None
                raise BingSessionError(f"bing HTTP {exc.code}") from exc
            raise
        if not isinstance(payload, list) or not payload:
            code = payload.get("statusCode") if isinstance(payload, dict) else None
            if code == 400:
                # texto grande demais (>1000 caracteres) ou invalido: nao adianta trocar sessao
                raise ValueError("bing statusCode 400")
            self._local.sess = None
            raise BingSessionError(f"bing statusCode {code}")
        try:
            out = payload[0]["translations"][0]["text"]
        except (KeyError, IndexError, TypeError) as exc:
            raise ValueError("resposta do Bing fora do formato") from exc
        if not isinstance(out, str) or not out.strip():
            raise ValueError("resposta vazia do tradutor")
        return out

    def fetch_single(self, text: str, timeout: float) -> str:
        return self._request(text, timeout)

    def fetch_batch(self, texts: list, timeout: float) -> list:
        # cada item vira uma linha marcada; o Bing preserva <a i="N">...</a> e as quebras
        q = "\n".join('<a i="%d">%s</a>' % (i, html.escape(t, quote=False))
                      for i, t in enumerate(texts))
        out = self._request(q, timeout)
        return parse_batch_html(out, len(texts))


class GoogleBackend:
    name = "google"

    def fetch_single(self, text: str, timeout: float) -> str:
        return fetch_translation(text, timeout)

    def fetch_batch(self, texts: list, timeout: float) -> list:
        return fetch_batch(texts, timeout)


def make_backend(name: str):
    return BingBackend() if name == "bing" else GoogleBackend()


BATCH_MAX_ITEMS = 25
# O Bing recusa (statusCode 400) o campo text com mais de 1000 caracteres; 850 da margem
# para tags, escapes HTML e quebras de linha. O Google tambem aceita lotes desse tamanho.
BATCH_MAX_CHARS = 850


def make_batches(keys: list) -> tuple:
    """Separa chaves em lotes HTML e em strings que precisam de requisicao individual
    (com quebra de linha ou muito longas). O custo de cada item e o tamanho real dele
    no lote (tag <a i="N"></a>, texto escapado e quebra de linha)."""
    batchable, singles = [], []
    for k in keys:
        if "\n" in k or "\r" in k or len(k) > 350:
            singles.append(k)
        else:
            batchable.append(k)
    batches, cur, cur_len = [], [], 0

    def item_cost(k, idx):
        esc = html.escape(k, quote=False)
        return len('<a i="">') + len(str(idx)) + len(esc) + len("</a>") + 1

    for k in batchable:
        cost = item_cost(k, len(cur))
        if cur and (len(cur) >= BATCH_MAX_ITEMS or cur_len + cost > BATCH_MAX_CHARS):
            batches.append(cur)
            cur, cur_len = [], 0
            cost = item_cost(k, 0)
        cur.append(k)
        cur_len += cost
    if cur:
        batches.append(cur)
    return batches, singles


def translate_missing(keys: list, cache: dict, cache_path: str, workers: int,
                      timeout: float, retries: int, use_batch: bool = True,
                      backend: str = "google") -> dict:
    """Traduz as chaves ausentes do cache. Devolve estatisticas da rede."""
    result = {"pedidas": len(keys), "obtidas": 0, "falhas": 0, "abortadas": 0,
              "lotes": 0, "lotes_ok": 0, "rede_indisponivel": False}
    if not keys:
        return result
    bk = make_backend(backend)
    bk_single, bk_batch = bk.fetch_single, bk.fetch_batch
    abort_after = 2 if backend == "google" else max(6, workers * 2)
    lock = threading.Lock()
    abort = threading.Event()
    state = {"streak": 0, "desde_save": 0}

    if use_batch:
        batches, singles = make_batches(keys)
    else:
        batches, singles = [], list(keys)
    tasks = [("batch", b) for b in batches] + [("single", k) for k in singles]
    result["lotes"] = len(batches)

    def call(fn, payload, is_batch: bool):
        """Chama fn(payload, timeout) com retentativas. Devolve (valor, erro)."""
        delay = 1.5
        last_err = ""
        for _ in range(retries + 1):
            if abort.is_set():
                return None, "abortado"
            try:
                val = fn(payload, timeout)
                with lock:
                    state["streak"] = 0
                return val, None
            except urllib.error.HTTPError as exc:
                last_err = f"HTTP {exc.code}"
                if exc.code == 429:
                    with lock:
                        state["streak"] += 1
                        blocked = state["streak"] >= abort_after
                        if blocked:
                            abort.set()
                    if blocked:
                        return None, last_err
                    retry_after = exc.headers.get("Retry-After") if exc.headers else None
                    wait = float(retry_after) if retry_after and retry_after.isdigit() else delay
                    time.sleep(min(wait, 30.0))
                elif 500 <= exc.code < 600:
                    time.sleep(delay)
                else:
                    return None, last_err
            except ValueError as exc:
                if is_batch:
                    return None, "parse"
                last_err = str(exc)
                return None, last_err
            except Exception as exc:  # timeout, DNS, JSON invalido...
                last_err = type(exc).__name__
                time.sleep(delay)
            delay = min(delay * 2.0, 20.0)
        return None, last_err

    def do_single(key: str):
        val, err = call(bk_single, key, False)
        if val is not None and val.strip():
            return key, val, None
        return key, None, err or "vazio"

    def do_batch(items: list, depth: int = 0):
        if abort.is_set():
            return [(k, None, "abortado") for k in items]
        vals, err = call(bk_batch, items, True)
        if vals is not None:
            out = []
            for k, v in zip(items, vals):
                if v and v.strip():
                    out.append((k, v, None))
                else:
                    out.append((k, None, "vazio"))
            return out
        if err == "abortado" or abort.is_set() or err != "parse":
            return [(k, None, err) for k in items]
        # formato inesperado: divide o lote; em ultimo caso, requisicoes individuais
        if len(items) > 1 and depth < 2:
            mid = len(items) // 2
            return do_batch(items[:mid], depth + 1) + do_batch(items[mid:], depth + 1)
        return [do_single(k) for k in items]

    def run_task(task):
        kind, payload = task
        if kind == "batch":
            return do_batch(payload)
        return [do_single(payload)]

    t0 = time.time()
    done_tasks = 0
    total_tasks = len(tasks)
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, workers)) as pool:
        futures = [pool.submit(run_task, task) for task in tasks]
        for fut in concurrent.futures.as_completed(futures):
            items = fut.result()
            done_tasks += 1
            with lock:
                any_ok = False
                for key, pt, err in items:
                    if pt is not None:
                        cache[key] = {"pt": pt}
                        result["obtidas"] += 1
                        any_ok = True
                    elif err == "abortado":
                        result["abortadas"] += 1
                    else:
                        result["falhas"] += 1
                if any_ok:
                    result["lotes_ok"] += 1
                state["desde_save"] += sum(1 for _, pt, _ in items if pt is not None)
                if state["desde_save"] >= 25:
                    save_cache(cache_path, cache)
                    state["desde_save"] = 0
            if done_tasks % 5 == 0 or done_tasks == total_tasks or total_tasks <= 10:
                print(f"  traducao: {done_tasks}/{total_tasks} tarefas | obtidas={result['obtidas']} "
                      f"falhas={result['falhas']} abortadas={result['abortadas']} "
                      f"({time.time() - t0:.1f}s)", flush=True)
    save_cache(cache_path, cache)
    result["rede_indisponivel"] = abort.is_set()
    return result


# ---------------------------------------------------------------------------------------------
# Aplicacao in-place e gravacao do overlay
# ---------------------------------------------------------------------------------------------


def select_repack(recs: list, verdicts: dict, budget: int) -> dict:
    """Escolhe, por tabela, as traducoes que entram no pool repactado.

    O orcamento e a soma dos espacos livres da tabela (gaps). Traducoes que encolhem
    (delta <= 0) entram sempre e liberam espaco; as que crescem (delta > 0) sao
    escolhidas por menor delta (mais ocorrencias primeiro no empate) ate o limite.
    """
    groups = {}
    for r in recs:
        if r["len"] == 0:
            continue
        src = r["text"]
        if src in groups:
            info = groups[src]
            if info is not None:
                groups[src] = (info[0], info[1], info[2] + 1)
            continue
        verdict, text = verdicts.get(src, ("sem_traducao", None))
        if text is None:
            groups[src] = None
            continue
        delta = utf16_len(text) - utf16_len(src)
        if delta > 0 and verdict != "nao_cabe":
            groups[src] = None
        else:
            groups[src] = (text, delta, 1)
    chosen = {}
    credit = 0
    for src, info in groups.items():
        if info is None:
            continue
        text, delta, occ = info
        if delta <= 0:
            chosen[src] = text
            credit += -delta * occ
    cap = budget + credit
    spent = 0
    positives = []
    for src, info in groups.items():
        if info is None:
            continue
        text, delta, occ = info
        if delta > 0:
            positives.append((delta, -occ, src, text))
    positives.sort()
    for delta, neg_occ, src, text in positives:
        cost = delta * (-neg_occ)
        if spent + cost <= cap:
            spent += cost
            chosen[src] = text
    return chosen


def apply_to_file(name: str, raw: bytes, verdicts: dict, stats: Counter,
                  mode: str = "total") -> tuple:
    """Aplica as traducoes no stream 1. Devolve (bytes_novos, ocorrencias_aplicadas, parsed).

    mode="total" (padrao): traduz todas as strings elegiveis. Anexa um novo pool de
    strings ao fim do blob descompactado (alinhado a 16 bytes) e aponta f0/f1 dos
    registros traduzidos para ele, deduplicando por texto traduzido dentro do
    arquivo. O blob original fica intacto (so os cabecalhos dos registros mudam).
    mode="in-place": in-place estrito (so strings que cabem no proprio slot).
    mode="repack": experimental; repactua o pool de cada tabela dentro da mesma regiao
    (atualiza f0/f1 de todos os registros e reaproveita o NUL das strings vizinhas
    para os registros vazios). Nao validado em jogo.
    """
    if mode not in ("total", "in-place", "repack"):
        raise ValueError(f"modo de aplicacao invalido: {mode}")
    parsed = parse_xen(raw)
    blob = bytearray(parsed["streams"][0]["blob"])
    tables = detect_tables(bytes(blob))
    applied = 0
    if mode == "total":
        # Novo pool no fim do blob descompactado. O blob original nao e alterado:
        # somente f0/f1 dos registros traduzidos e o pool anexado mudam.
        pool_start = _align16(len(blob))
        blob.extend(b"\x00" * (pool_start - len(blob)))
        pool_by_text = {}
        expected = {}
        for table in tables:
            base = table["base"]
            for rec in table["records"]:
                if rec["len"] == 0:
                    continue
                verdict, new_text = verdicts.get(rec["text"], ("sem_traducao", None))
                if new_text is None or verdict not in ("ok", "nao_cabe"):
                    continue
                sp = pool_by_text.get(new_text)
                if sp is None:
                    sp = len(blob)
                    blob.extend(new_text.encode("utf-16-be") + b"\x00\x00")
                    pool_by_text[new_text] = sp
                    stats["pool_strings_unicas"] += 1
                else:
                    stats["pool_reuso"] += 1
                f0 = sp - base
                if f0 <= 0 or f0 > 0xFFFFFFFF:
                    raise XenError(f"total: offset invalido em {name} ({rec['pos']:#x})")
                struct.pack_into(">II", blob, rec["pos"], f0, utf16_len(new_text))
                expected[rec["pos"]] = new_text
                stats["realocada_ok" if verdict == "ok" else "realocada_nao_cabe"] += 1
                applied += 1
        if not applied:
            return raw, 0, parsed
        blob.extend(b"\x00" * (_align16(len(blob)) - len(blob)))
        blob_now = bytes(blob)
        new_tables = detect_tables(blob_now)
        if [(t["base"], t["count"]) for t in new_tables] != \
                [(t["base"], t["count"]) for t in tables]:
            raise XenError(f"total: deteccao de tabelas mudou em {name}")
        pool_spans = set(pool_by_text.values())
        for tab0, tab1 in zip(tables, new_tables):
            base = tab0["base"]
            for r0, r1 in zip(tab0["records"], tab1["records"]):
                want = expected.get(r0["pos"])
                if want is None:
                    if r1["text"] != r0["text"] or r1["f0"] != r0["f0"] or \
                            r1["len"] != r0["len"]:
                        raise XenError(
                            f"total: registro intocado mudou em {name} ({r0['pos']:#x})")
                    continue
                if r1["text"] != want or r1["len"] != utf16_len(want) or \
                        r1["hash"] != r0["hash"] or r1["f5"] != r0["f5"] or \
                        r1["sp"] not in pool_spans or r1["sp"] < pool_start or \
                        r1["f0"] != r1["sp"] - base:
                    raise XenError(f"total: validacao falhou em {name} ({r0['pos']:#x})")
        return rebuild_xen(raw, parsed, blob_now), applied, parsed
    for table in tables:
        recs = table["records"]
        region_start = table["start"] + 24 * table["count"]
        nonempty = [r for r in recs if r["len"] > 0]
        if mode == "repack" and nonempty:
            min_sp = min(r["sp"] for r in nonempty)
            last_end = max(r["end"] for r in nonempty)
            pack_start = max(region_start, min_sp)
            capacity = last_end - pack_start
            used = sum(r["end"] - r["sp"] for r in nonempty)
            budget = capacity - used
            if capacity > 0 and budget >= 0:
                chosen = select_repack(recs, verdicts, budget)
                layout = {}
                cursor = pack_start
                for r in nonempty:
                    text = chosen.get(r["text"], r["text"])
                    nlen = utf16_len(text)
                    layout[r["pos"]] = (cursor, nlen, text)
                    cursor += 2 * (nlen + 1)
                if cursor <= last_end:
                    cur_end = None
                    for r in recs:
                        if r["len"] > 0:
                            sp, nlen, text = layout[r["pos"]]
                            blob[sp:sp + 2 * (nlen + 1)] = text.encode("utf-16-be") + b"\x00\x00"
                            struct.pack_into(">I", blob, r["pos"], sp - table["base"])
                            struct.pack_into(">I", blob, r["pos"] + 4, nlen)
                            cur_end = sp + 2 * (nlen + 1)
                            if r["text"] in chosen:
                                applied += 1
                                stats["repack_traduzida"] += 1
                            else:
                                stats["repack_reposicionada"] += 1
                        else:
                            new_sp = (cur_end - 2) if cur_end is not None else table["base"]
                            struct.pack_into(">I", blob, r["pos"], new_sp - table["base"])
                            blob[new_sp:new_sp + 2] = b"\x00\x00"
                    if cursor < last_end:
                        blob[cursor:last_end] = b"\x00" * (last_end - cursor)
                    blob_now = bytes(blob)
                    for r in recs:
                        nr = read_record(blob_now, table["base"], r["pos"])
                        want = chosen.get(r["text"], r["text"]) if r["len"] > 0 else ""
                        if nr is None or nr["text"] != want:
                            raise XenError(f"repack: validacao falhou em {name} ({r['pos']:#x})")
                    stats["tabelas_repactadas"] += 1
                    continue
                stats["repack_sem_espaco"] += 1
        # in-place estrito
        spans = sorted((r["sp"], r["end"], r["pos"]) for r in recs if r["len"] > 0)
        overlap = set()
        for (s1, e1, p1), (s2, e2, p2) in zip(spans, spans[1:]):
            if s2 < e1:
                overlap.add(p1)
                overlap.add(p2)
        for rec in recs:
            if rec["len"] == 0:
                continue
            verdict, new_text = verdicts.get(rec["text"], ("sem_traducao", None))
            if verdict != "ok" or new_text is None:
                continue
            if rec["pos"] in overlap or rec["sp"] < region_start:
                stats["ocorrencia_slot_invalido"] += 1
                continue
            nlen = utf16_len(new_text)
            if 2 * (nlen + 1) > (rec["end"] - rec["sp"]):
                stats["ocorrencia_nao_cabe"] += 1
                continue
            slot = new_text.encode("utf-16-be") + b"\x00\x00"
            slot += b"\x00" * ((rec["end"] - rec["sp"]) - len(slot))
            blob[rec["sp"]:rec["end"]] = slot
            struct.pack_into(">I", blob, rec["pos"] + 4, nlen)
            applied += 1
    new_raw = raw
    if applied:
        new_raw = rebuild_xen(raw, parsed, bytes(blob))
    return new_raw, applied, parsed


def main(argv=None) -> int:
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass

    ap = argparse.ArgumentParser(
        description="Gera overlay de traducao PT-BR (total por padrao) em traducao_ptbr/.")
    ap.add_argument("--game", default=os.path.join(REPO_ROOT, "game", "Packages", "us"),
                    help="pasta com os .xen originais (padrao: game/Packages/us)")
    ap.add_argument("--out", default=os.path.join(REPO_ROOT, "traducao_ptbr"),
                    help="pasta de saida do overlay (padrao: traducao_ptbr)")
    ap.add_argument("--cache", default=os.path.join(SCRIPT_DIR, ".cache", "traducao_ptbr.json"),
                    help="arquivo de cache de traducoes (padrao: tools/.cache/traducao_ptbr.json)")
    ap.add_argument("--backend", choices=("google", "bing"), default="google",
                    help="servico de traducao: google (padrao) ou bing (fallback)")
    ap.add_argument("--workers", type=int, default=2, help="threads de traducao (padrao: 2)")
    ap.add_argument("--timeout", type=float, default=20.0, help="timeout HTTP (e timeout da pagina Bing) em segundos")
    ap.add_argument("--max-retries", type=int, default=3, help="tentativas por requisicao")
    ap.add_argument("--no-batch", action="store_true",
                    help="uma string por requisicao (sem lotes HTML; gasta mais requisicoes)")
    ap.add_argument("--offline", action="store_true", help="nao acessa a rede; usa so o cache")
    mode_group = ap.add_mutually_exclusive_group()
    mode_group.add_argument("--in-place", action="store_true",
                            help="in-place estrito: so aplica traducoes que cabem no slot "
                                 "original (as demais permanecem em ingles)")
    mode_group.add_argument("--repack", action="store_true",
                            help="experimental: repactua o pool de strings de cada tabela para aplicar "
                                 "traducoes maiores que o slot original (nao validado em jogo)")
    ap.add_argument("--dry-run", action="store_true", help="calcula estatisticas sem gravar overlay")
    args = ap.parse_args(argv)
    mode = "repack" if args.repack else ("in-place" if args.in_place else "total")

    game_dir = os.path.abspath(args.game)
    out_dir = os.path.abspath(args.out)
    cache_path = os.path.abspath(args.cache)
    if not os.path.isdir(game_dir):
        print(f"ERRO: pasta do jogo nao encontrada: {game_dir}", file=sys.stderr)
        return 1

    # 1) le os arquivos e coleta strings unicas
    files = {}
    unique_order = []
    unique_seen = {}
    rec_total = 0
    rec_nonempty = 0
    tables_total = 0
    stubs = 0
    for name in sorted(os.listdir(game_dir)):
        if not name.lower().endswith(".xen"):
            continue
        path = os.path.join(game_dir, name)
        if not os.path.isfile(path):
            continue
        try:
            raw = open(path, "rb").read()
            if len(raw) < XEN_HEADER:
                stubs += 1
                continue
            comp1, comp2 = struct.unpack_from(">I", raw, OFF_COMP1)[0], struct.unpack_from(">I", raw, OFF_COMP2)[0]
            if comp1 == 0 and comp2 == 0:
                stubs += 1  # pacote stub vazio do jogo (sem streams zlib)
                continue
            parsed = parse_xen(raw)
        except (OSError, XenError) as exc:
            print(f"AVISO: {name}: {exc}", file=sys.stderr)
            continue
        tables = detect_tables(parsed["streams"][0]["blob"])
        files[name] = {"raw": raw, "parsed": parsed, "tables": tables}
        if not tables:
            continue
        tables_total += len(tables)
        for table in tables:
            for rec in table["records"]:
                rec_total += 1
                if rec["len"] == 0:
                    continue
                rec_nonempty += 1
                if rec["text"] not in unique_seen:
                    unique_seen[rec["text"]] = len(unique_order)
                    unique_order.append(rec["text"])

    print(f"Arquivos .xen: {len(files)} | com tabelas: "
          f"{sum(1 for f in files.values() if f['tables'])} | tabelas: {tables_total}"
          + (f" | stubs vazios ignorados: {stubs}" if stubs else ""))
    print(f"Registros: {rec_total} ({rec_nonempty} com texto) | strings unicas: {len(unique_order)}")

    # 2) cache + traducao das chaves faltantes
    cache = load_cache(cache_path)
    if not isinstance(cache, dict):
        cache = {}
    eligible_keys = []
    skip_stats = Counter()
    for src in unique_order:
        reason = skip_reason(src)
        if reason:
            skip_stats["ignorada_" + reason] += 1
            continue
        _, key, _ = split_edges(src)
        if key:
            eligible_keys.append(key)
    eligible_keys = sorted(set(eligible_keys))
    missing = [k for k in eligible_keys
               if not (isinstance(cache.get(k), dict) and isinstance(cache[k].get("pt"), str))]
    print(f"Strings elegiveis: {len(eligible_keys)} | no cache: "
          f"{len(eligible_keys) - len(missing)} | faltando: {len(missing)}")
    net = {"pedidas": 0, "obtidas": 0, "falhas": 0, "abortadas": 0, "lotes": 0, "lotes_ok": 0,
           "rede_indisponivel": False}
    if missing and not args.offline:
        print(f"Traduzindo {len(missing)} strings (backend={args.backend}, "
              f"workers={max(1, args.workers)}, lotes={'nao' if args.no_batch else 'sim'})...",
              flush=True)
        net = translate_missing(missing, cache, cache_path, max(1, args.workers),
                                args.timeout, max(0, args.max_retries),
                                use_batch=not args.no_batch, backend=args.backend)
        if net["rede_indisponivel"]:
            print("AVISO: tradutor bloqueou as requisicoes (HTTP 429). "
                  "As strings ja traduzidas ficaram no cache; rode de novo mais tarde.")
    elif missing:
        print(f"Modo offline: {len(missing)} strings sem traducao no cache serao mantidas em ingles.")
    still_missing = [k for k in eligible_keys
                     if not (isinstance(cache.get(k), dict) and isinstance(cache[k].get("pt"), str))]
    print(f"Strings ainda sem traducao no cache: {len(still_missing)}")

    # 3) veredito por string unica (build_verdicts ja contabiliza as ignoradas)
    verdicts, vstats = build_verdicts(unique_order, cache)
    oc = Counter()
    for src in unique_order:
        verdict, _ = verdicts.get(src, ("ignorada", None))
        oc[verdict] += 1
    print("Strings unicas -> " + " | ".join(
        f"{k}={v}" for k, v in sorted(oc.items()) if v))
    if skip_stats:
        print("Ignoradas -> " + " | ".join(f"{k.replace('ignorada_', '')}={v}"
                                            for k, v in sorted(skip_stats.items())))

    # 4) aplica e grava
    out_pkg = os.path.join(out_dir, "Packages", "us")
    report_files = []
    written = []
    total_occ = 0
    app_stats = Counter()
    if not args.dry_run:
        os.makedirs(out_pkg, exist_ok=True)
    print(f"Modo de aplicacao: {mode}")
    for name, info in files.items():
        if not info["tables"]:
            continue
        try:
            new_raw, applied, parsed = apply_to_file(name, info["raw"], verdicts, app_stats,
                                                     mode=mode)
        except XenError as exc:
            print(f"ERRO ao processar {name}: {exc}", file=sys.stderr)
            report_files.append({"arquivo": name, "erro": str(exc)})
            continue
        total_occ += applied
        out_name = os.path.join(out_pkg, name)
        changed = bool(applied) and new_raw != info["raw"]
        if not args.dry_run:
            if changed:
                with open(out_name, "wb") as fh:
                    fh.write(new_raw)
                written.append(name)
            elif os.path.isfile(out_name):
                os.remove(out_name)  # overlay antigo sem traducoes aplicaveis
        comp1_old = struct.unpack_from(">I", info["raw"], OFF_COMP1)[0]
        comp1_new = struct.unpack_from(">I", new_raw, OFF_COMP1)[0]
        uncomp1_old = struct.unpack_from(">I", info["raw"], OFF_UNCOMP1)[0]
        uncomp1_new = struct.unpack_from(">I", new_raw, OFF_UNCOMP1)[0]
        report_files.append({
            "arquivo": name, "tabelas": len(info["tables"]),
            "ocorrencias_aplicadas": applied, "gravado": changed and not args.dry_run,
            "tamanho_origem": len(info["raw"]), "tamanho_saida": len(new_raw),
            "stream1_comprimido_origem": comp1_old, "stream1_comprimido_saida": comp1_new,
            "stream1_descompactado_origem": uncomp1_old,
            "stream1_descompactado_saida": uncomp1_new,
            "stream2_preservado": len(parsed["streams"]) > 1,
        })

    limitacao = {
        "total": ("Traducao total: aplica in-place quando a traducao cabe no slot original "
                  "e realoca as demais para um novo pool anexado ao fim do blob "
                  "descompactado (stream 1); comp1/uncomp1 atualizados e stream 2 "
                  "preservado byte a byte."),
        "in-place": ("Traducao parcial in-place: so aplica strings cuja traducao cabe no "
                     "mesmo slot UTF-16 do original; as demais permanecem em ingles."),
        "repack": ("Modo experimental repack: repactua o pool de cada tabela na mesma "
                   "regiao para aplicar traducoes maiores (nao validado em jogo)."),
    }[mode]
    report = {
        "ferramenta": "tools/traduzir_ptbr.py",
        "data_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "modo": "dry-run" if args.dry_run else ("offline" if args.offline else "online"),
        "backend": None if args.offline else args.backend,
        "modo_aplicacao": mode,
        "repack": mode == "repack",
        "jogo_dir": game_dir,
        "saida_dir": out_dir,
        "arquivos_xen": len(files),
        "arquivos_stub_vazios": stubs,
        "arquivos_com_tabelas": sum(1 for f in files.values() if f["tables"]),
        "tabelas": tables_total,
        "registros_total": rec_total,
        "registros_com_texto": rec_nonempty,
        "strings_unicas": len(unique_order),
        "rede": net,
        "strings_sem_traducao_no_cache": len(still_missing),
        "strings": dict(sorted(vstats.items())),
        "vereditos_unicos": dict(sorted(oc.items())),
        "aplicacao": dict(sorted(app_stats.items())),
        "ocorrencias_aplicadas": total_occ,
        "arquivos_gravados": written,
        "arquivos": report_files,
        "limitacao": limitacao,
    }
    if not args.dry_run:
        os.makedirs(out_dir, exist_ok=True)
        report_path = os.path.join(out_dir, "relatorio_ptbr.json")
        with open(report_path, "w", encoding="utf-8") as fh:
            json.dump(report, fh, ensure_ascii=False, indent=2)
        print(f"Overlay gravado em: {out_pkg}")
        print(f"Arquivos .xen gravados: {len(written)} | ocorrencias traduzidas: {total_occ}")
        print(f"Aplicacao -> " + " | ".join(f"{k}={v}" for k, v in sorted(app_stats.items())))
        print(f"Relatorio: {report_path}")
    else:
        print(f"Dry-run: {total_occ} ocorrencias seriam traduzidas "
              f"({sum(1 for f in report_files if f.get('ocorrencias_aplicadas'))} arquivos).")
        print("Aplicacao -> " + " | ".join(f"{k}={v}" for k, v in sorted(app_stats.items())))

    return 2 if still_missing else 0


if __name__ == "__main__":
    sys.exit(main())
