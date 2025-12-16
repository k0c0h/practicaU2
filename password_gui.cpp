#include <SFML/Graphics.hpp>
#include <omp.h>
#include <iostream>
#include <string>
#include <atomic>
#include <vector>
#include <cmath>
#include <fstream>

using namespace std;

// ================= CONFIGURACIÓN =================
const string CHARSET = "abcdefghijklmnopqrstuvwxyz0123456789";
const int MAX_LENGTH = 6;

atomic<bool> encontrada(false);
long long progreso = 0;
atomic<long long> intentoEncontrado(0);
atomic<int> hiloGanador(-1);

string resultado;
size_t hashObjetivo;

vector<string> estadoHilos;

// ================= HASH CONTROLADO =================
size_t hashControlado(const string &s)
{
    size_t h = 0;
    for (char c : s)
    {
        h = (h * 131) ^ c;
        for (int i = 0; i < 200; i++) // carga artificial
            h = (h << 1) ^ (h >> 1);
    }
    return h;
}

// ================= GENERADOR =================
string generarCombinacion(long long num, int length)
{
    string s(length, CHARSET[0]);
    int base = CHARSET.size();
    for (int i = length - 1; i >= 0; i--)
    {
        s[i] = CHARSET[num % base];
        num /= base;
    }
    return s;
}

// ================= FORTALEZA =================
string fortaleza()
{
    if (resultado.size() <= 2)
        return "DEBIL";
    if (resultado.size() == 3)
        return "MEDIA";
    return "FUERTE";
}

// ================= SECUENCIAL =================
bool fuerzaBrutaSecuencial()
{
    encontrada = false;
    progreso = 0;
    hiloGanador = 0;

    for (int len = 1; len <= MAX_LENGTH && !encontrada; len++)
    {
        long long total = 1;
        for (int k = 0; k < len; k++)
            total *= CHARSET.size();

        for (long long i = 0; i < total; i++)
        {
            string intento = generarCombinacion(i, len);
            progreso++;

            if (hashControlado(intento) == hashObjetivo)
            {
                resultado = intento;
                intentoEncontrado = progreso; // ya NO es .load()
                encontrada = true;
                return true;
            }
        }
    }
    return false;
}


// ================= PARALELO =================
bool fuerzaBrutaParalela(int hilos)
{
    encontrada = false;
    progreso = 0;
    hiloGanador = -1;

    estadoHilos.assign(hilos, "Trabajando...");
    omp_set_num_threads(hilos);

    for (int len = 1; len <= MAX_LENGTH && !encontrada; len++)
    {
        long long total = 1;
        for (int k = 0; k < len; k++)
            total *= CHARSET.size();

#pragma omp parallel for schedule(static) reduction(+:progreso)
        for (long long i = 0; i < total; i++)
        {
            if (encontrada)
                continue;

            progreso++;

            int tid = omp_get_thread_num();
            string intento = generarCombinacion(i, len);

            if (hashControlado(intento) == hashObjetivo)
            {
#pragma omp critical
                {
                    if (!encontrada)
                    {
                        resultado = intento;
                        intentoEncontrado = progreso;
                        hiloGanador = tid;
                        encontrada = true;
                    }
                }
            }
        }
    }
    return encontrada;
}

// ================= MAIN =================
int main()
{
    sf::RenderWindow window(sf::VideoMode(900, 650),
                            "Cracking Paralelo - Visual");

    sf::Font font;
    font.loadFromFile("arial.ttf");

    string password;
    bool escribiendo = false;

    double tSec = 0, tPar = 0, speedup = 0, eficiencia = 0;

    // ===== UI =====
    sf::Text titulo("Cracking de Contrasenas con Paralelismo", font, 22);
    titulo.setPosition(20, 10);

    sf::RectangleShape inputBox({300, 30});
    inputBox.setPosition(20, 50);
    inputBox.setFillColor(sf::Color::White);

    sf::Text inputText("", font, 18);
    inputText.setPosition(25, 55);
    inputText.setFillColor(sf::Color::Black);

    sf::RectangleShape btnSec({150, 35});
    btnSec.setPosition(20, 100);
    btnSec.setFillColor(sf::Color(120, 200, 120));

    sf::RectangleShape btnHalf({150, 35});
    btnHalf.setPosition(190, 100);
    btnHalf.setFillColor(sf::Color(120, 200, 120));

    sf::RectangleShape btnMax({150, 35});
    btnMax.setPosition(360, 100);
    btnMax.setFillColor(sf::Color(120, 200, 120));

    sf::Text t1("Secuencial", font, 14);
    t1.setPosition(55, 108);
    sf::Text t2("Mitad hilos", font, 14);
    t2.setPosition(220, 108);
    sf::Text t3("Max hilos", font, 14);
    t3.setPosition(395, 108);

    sf::Text info("", font, 16);
    info.setPosition(20, 150);

    sf::Text estado("", font, 14);
    estado.setPosition(20, 280);

    while (window.isOpen())
    {
        sf::Event e;
        while (window.pollEvent(e))
        {
            if (e.type == sf::Event::Closed)
                window.close();

            if (e.type == sf::Event::TextEntered && escribiendo)
            {
                if (e.text.unicode == 8 && !password.empty())
                    password.pop_back();
                else if (e.text.unicode < 128 && isprint(e.text.unicode))
                    password += static_cast<char>(e.text.unicode);
                inputText.setString(password);
            }

            if (e.type == sf::Event::MouseButtonPressed)
            {
                auto m = sf::Mouse::getPosition(window);
                escribiendo = inputBox.getGlobalBounds().contains(m.x, m.y);

                hashObjetivo = hashControlado(password);

                if (btnSec.getGlobalBounds().contains(m.x, m.y))
                {
                    double ini = omp_get_wtime();
                    fuerzaBrutaSecuencial();
                    tSec = omp_get_wtime() - ini;
                }

                if (btnHalf.getGlobalBounds().contains(m.x, m.y))
                {
                    int h = max(1, omp_get_max_threads() / 2);

                    // SECUENCIAL
                    double ini = omp_get_wtime();
                    fuerzaBrutaSecuencial();
                    tSec = omp_get_wtime() - ini;

                    // PARALELO
                    ini = omp_get_wtime();
                    fuerzaBrutaParalela(h);
                    tPar = omp_get_wtime() - ini;

                    speedup = tSec / tPar;
                    eficiencia = speedup / h;
                    ofstream file("resultados.csv", ios::app);

                    // Escribir cabecera solo si el archivo está vacío
                    if (file.tellp() == 0)
                    {
                        file << "Modo,Hilos,TiempoSec,TiempoPar,Speedup,Eficiencia\n";
                    }

                    file << "Paralelo," << h << ","
                         << tSec << ","
                         << tPar << ","
                         << speedup << ","
                         << eficiencia << "\n";

                    file.close();
                }

                if (btnMax.getGlobalBounds().contains(m.x, m.y))
                {
                    int h = omp_get_max_threads();

                    double ini = omp_get_wtime();
                    fuerzaBrutaSecuencial();
                    tSec = omp_get_wtime() - ini;

                    ini = omp_get_wtime();
                    fuerzaBrutaParalela(h);
                    tPar = omp_get_wtime() - ini;

                    speedup = tSec / tPar;
                    eficiencia = speedup / h;

                    ofstream file("resultados.csv", ios::app);
                    if (file.tellp() == 0)
                    {
                        file << "Modo,Hilos,TiempoSec,TiempoPar,Speedup,Eficiencia\n";
                    }

                    file << "Paralelo," << h << ","
                         << tSec << ","
                         << tPar << ","
                         << speedup << ","
                         << eficiencia << "\n";

                    file.close();
                }
            }
        }

        string hilosTxt;
        for (auto &s : estadoHilos)
            hilosTxt += s + "\n";

        estado.setString(hilosTxt);

        info.setString(
            encontrada ? "ENCONTRADA: " + resultado +
                             "\nIntento: " + to_string(intentoEncontrado.load()) +
                             "\nHilo ganador: " + to_string(hiloGanador.load()) +
                             "\nFortaleza: " + fortaleza() +
                             "\nTiempo Secuencial: " + to_string(tSec) + " s" +
                             "\nTiempo Paralelo: " + to_string(tPar) + " s" +
                             "\nSpeedup: " + to_string(speedup) +
                             "\nEficiencia: " + to_string(eficiencia)
                       : "Buscando...");

        window.clear(sf::Color(30, 30, 30));
        window.draw(titulo);
        window.draw(inputBox);
        window.draw(inputText);
        window.draw(btnSec);
        window.draw(btnHalf);
        window.draw(btnMax);
        window.draw(t1);
        window.draw(t2);
        window.draw(t3);
        window.draw(info);
        window.draw(estado);
        window.display();
    }
    return 0;
}
