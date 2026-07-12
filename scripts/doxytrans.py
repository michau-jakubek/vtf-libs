import os
import sys
import regex as re
import argparse
from google import genai
from google.genai import types

# Inicjalizacja klienta Gemini (automatycznie pobiera klucz ze zmiennej GEMINI_API_KEY)
client = genai.Client()

SYSTEM_INSTRUCTION = """
Jesteś profesjonalnym tłumaczem technicznym i programistą C++. 
Twoim zadaniem jest przetłumaczenie komentarzy Doxygen z języka polskiego na język angielski.

Zasady krytyczne:
1. Tłumacz TYLKO i WYŁĄCZNIE tekst opisu wewnątrz komentarza.
2. ZACHOWAJ nienaruszone wszystkie tagi Doxygena (np. @param, @return, @brief, @note, <summary>, </summary>).
3. Pod żadnym pozorem nie dopisuj żadnego kodu C++ na końcu komentarza, nawet jeśli uważasz, że pasuje do kontekstu. Twoja odpowiedź musi kończyć się dokładnie na znaczniku zamykającym komentarz (np. */ lub ostatnim ///).
4. Nie tłumacz nazw zmiennych, nazw funkcji ani typów danych.
5. Odpowiedz TYLKO przetłumaczonym komentarzem bez żadnych dodatkowych uwag czy bloków kodu markdown (```).
"""

def translate_comment(comment_text: str) -> str:
    """Wysyła pojedynczy blok komentarza do Gemini w celu przetłumaczenia."""
    try:
        response = client.models.generate_content(
            model="gemini-2.5-flash",
            contents=comment_text,
            config=types.GenerateContentConfig(
                system_instruction=SYSTEM_INSTRUCTION,
                temperature=0.1,
            )
        )
        translated = response.text.strip()
        
        if translated.startswith("```"):
            translated = re.sub(r"^```[a-zA-Z]*\n|```$", "", translated).strip()
            
        return translated
    except Exception as e:
        print(f"Błąd podczas tłumaczenia: {e}")
        return comment_text

def translate_file(file_path: str):
    print(f"Przetwarzanie pliku: {file_path}...")
    with open(file_path, 'r', encoding='utf-8') as f:
        content = f.read()

    # Precyzyjny regex: łapie komentarz, ale nie pożera wiszących spacji/nowych linii na końcu
    doxygen_pattern = r"(/\*\*[\s\S]*?\*/)|((?:^[ \t]*///.*(?:\n|$))+)"

    def replacer(match):
        comment = match.group(0)
        if not comment.strip() or len(comment.strip()) < 10:
            return comment
        
        # 1. Zachowujemy oryginalne białe znaki (entery/odstępy) na końcu komentarza
        #    dzięki temu kod poniżej nie zostanie przesunięty ani sklejony.
        match_str = comment.rstrip()
        trailing_whitespace = comment[len(match_str):]
        
        print("\nTłumaczenie bloku:")
        print(match_str)
        
        translated = translate_comment(match_str)
        
        print("Na:")
        print(translated)
        print("-" * 40)
        
        # 2. Sklejamy przetłumaczony komentarz z dokładnie takimi samymi enterami, jakie były na końcu
        return translated + trailing_whitespace

    new_content = re.sub(doxygen_pattern, replacer, content, flags=re.MULTILINE)

    with open(file_path, 'w', encoding='utf-8') as f:
        f.write(new_content)
    print(f"Zakończono: {file_path}\n")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Automatyczny tłumacz komentarzy Doxygen z PL na EN przy użyciu Gemini."
    )
    # Dodajemy wymagany argument pozycjonujący: ścieżkę do pliku
    parser.add_argument(
        "file_path", 
        type=str, 
        help="Ścieżka do pliku źródłowego C++ (.hpp, .h, .cpp, .inl), który chcesz przetłumaczyć"
    )

    args = parser.parse_args()

    # Walidacja, czy plik w ogóle istnieje
    if not os.path.exists(args.file_path):
        print(f"Error: Plik '{args.file_path}' nie istnieje!", file=sys.stderr)
        sys.exit(1)

    # Uruchomienie tłumaczenia
    try:
        translate_file(args.file_path)
        print("Tłumaczenie zakończone sukcesem!")
    except Exception as e:
        print(f"Wystąpił nieoczekiwany błąd podczas przetwarzania: {e}", file=sys.stderr)
        sys.exit(1)
