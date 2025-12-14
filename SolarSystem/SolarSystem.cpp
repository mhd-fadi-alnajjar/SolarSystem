#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cmath>
#include <cstdlib>

glm::vec3 camPos(0, 6, 35), camFront(0, -0.15f, -1), camUp(0, 1, 0);
float yaw = -90, pitch = -10, lastX = 0, lastY = 0;
bool firstMouse = true;
float deltaTime = 0, lastFrame = 0;

bool accelerating = false;
bool stoppedAtAlignment = false;
bool solarEclipse = false;
bool lunarEclipse = false;

float baseEarthSpeed = 0.15f, baseMoonSpeed = 0.5f;
float earthSpeed = baseEarthSpeed, moonSpeed = baseMoonSpeed;
float earthAccel = 3, moonAccel = 6;

glm::vec3 fixedEarthPos, fixedMoonPos;

void mouse_callback(GLFWwindow*, double x, double y) {
    if (firstMouse) { lastX = x; lastY = y; firstMouse = false; }
    float xo = (x - lastX) * 0.1f, yo = (lastY - y) * 0.1f;
    lastX = x; lastY = y;
    yaw += xo; pitch += yo;
    pitch = glm::clamp(pitch, -89.f, 89.f);
    camFront = glm::normalize(glm::vec3(
        cos(glm::radians(yaw)) * cos(glm::radians(pitch)),
        sin(glm::radians(pitch)),
        sin(glm::radians(yaw)) * cos(glm::radians(pitch))
    ));
}

void processInput(GLFWwindow* w) {
    float s = 6 * deltaTime;
    if (glfwGetKey(w, GLFW_KEY_W) == GLFW_PRESS) camPos += s * camFront;
    if (glfwGetKey(w, GLFW_KEY_S) == GLFW_PRESS) camPos -= s * camFront;
    if (glfwGetKey(w, GLFW_KEY_A) == GLFW_PRESS) camPos -= glm::normalize(glm::cross(camFront, camUp)) * s;
    if (glfwGetKey(w, GLFW_KEY_D) == GLFW_PRESS) camPos += glm::normalize(glm::cross(camFront, camUp)) * s;

    if (glfwGetKey(w, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(w, true);

    static bool gL = false, hL = false;

    if (glfwGetKey(w, GLFW_KEY_G) == GLFW_PRESS && !gL) {
        accelerating = true;
        stoppedAtAlignment = false;
        solarEclipse = true;
        lunarEclipse = false;
        gL = true;
    }
    if (glfwGetKey(w, GLFW_KEY_G) == GLFW_RELEASE) gL = false;

    if (glfwGetKey(w, GLFW_KEY_H) == GLFW_PRESS && !hL) {
        accelerating = true;
        stoppedAtAlignment = false;
        lunarEclipse = true;
        solarEclipse = false;
        hL = true;
    }
    if (glfwGetKey(w, GLFW_KEY_H) == GLFW_RELEASE) hL = false;

    if (glfwGetKey(w, GLFW_KEY_J) == GLFW_PRESS) {
        earthSpeed = baseEarthSpeed;
        moonSpeed = baseMoonSpeed;
        accelerating = false;
        stoppedAtAlignment = false;
        solarEclipse = lunarEclipse = false;
    }
}

void generateSphere(float r, int sec, int stk, std::vector<float>& v, std::vector<unsigned>& i) {
    const float PI = 3.1415926f;
    for (int s = 0; s <= stk; s++) {
        float sa = PI / 2 - s * PI / stk, xy = r * cos(sa), z = r * sin(sa);
        for (int t = 0; t <= sec; t++) {
            float ta = t * 2 * PI / sec;
            glm::vec3 p(xy * cos(ta), xy * sin(ta), z);
            glm::vec3 n = glm::normalize(p);
            v.insert(v.end(), { p.x,p.y,p.z,n.x,n.y,n.z });
        }
    }
    for (unsigned s = 0; s < stk; s++) {
        unsigned k1 = s * (sec + 1), k2 = k1 + sec + 1;
        for (unsigned t = 0; t < sec; t++, k1++, k2++) {
            if (s) i.insert(i.end(), { k1,k2,k1 + 1 });
            if (s != stk - 1) i.insert(i.end(), { k1 + 1,k2,k2 + 1 });
        }
    }
}

const char* vs = R"(#version 330 core
layout(location=0)in vec3 p;
layout(location=1)in vec3 n;
uniform mat4 MVP,M;
out vec3 FragPos,Normal;
void main(){
    FragPos=vec3(M*vec4(p,1));
    Normal=mat3(transpose(inverse(M)))*n;
    gl_Position=MVP*vec4(p,1);
})";

const char* fs = R"(#version 330 core
out vec4 C;
in vec3 FragPos,Normal;
uniform vec3 col,lightPos,viewPos;
uniform vec3 earthPos,moonPos;
uniform float earthR,moonR;
uniform bool emissive;
bool shadow(vec3 center,float r){
    vec3 L=lightPos-FragPos;
    vec3 P=center-FragPos;
    float t=dot(P,L)/dot(L,L);
    if(t<=0||t>=1) return false;
    vec3 Q=FragPos+t*L;
    return length(Q-center)<r;
}
void main(){
    if(emissive){C=vec4(col,1);return;}
    vec3 n=normalize(Normal);
    vec3 l=normalize(lightPos-FragPos);
    vec3 v=normalize(viewPos-FragPos);
    bool inShadow = shadow(earthPos,earthR) || shadow(moonPos,moonR);
    vec3 ambient=0.2*col;
    vec3 color = ambient;
    if(!inShadow){
        float d=max(dot(n,l),0);
        vec3 diff=d*col;
        vec3 r=reflect(-l,n);
        float s=pow(max(dot(v,r),0),16);
        vec3 spec=0.4*s*vec3(1);
        color += diff + spec;
    } else {
        vec3 moonDir = normalize(moonPos - FragPos);
        float diffMoon = max(dot(n, moonDir), 0);
        vec3 moonLight = vec3(0.1,0.1,0.2) * diffMoon;
        color += moonLight;
    }
    C = vec4(color,1);
})";

const char* star_vs = R"(#version 330 core
layout(location=0) in vec3 p;
uniform mat4 MVP;
void main(){
    gl_Position = MVP * vec4(p,1);
    gl_PointSize = 2.0;
})";

const char* star_fs = R"(#version 330 core
out vec4 C;
void main(){
    C = vec4(1,1,1,1);
})";

int main() {
    glfwInit();
    GLFWmonitor* primary = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(primary);
    GLFWwindow* w = glfwCreateWindow(mode->width, mode->height, "solar system", primary, NULL);
    glfwMakeContextCurrent(w);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);
    glfwSetCursorPosCallback(w, mouse_callback);
    glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glEnable(GL_DEPTH_TEST);

    std::vector<float>v; std::vector<unsigned>i;
    generateSphere(1, 48, 24, v, i);

    GLuint VAO, VBO, EBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, i.size() * 4, i.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, 6 * 4, (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, 0, 6 * 4, (void*)(3 * 4));
    glEnableVertexAttribArray(1);

    GLuint prog = glCreateProgram();
    auto c = [&](GLenum t, const char* s) {
        GLuint sh = glCreateShader(t);
        glShaderSource(sh, 1, &s, 0);
        glCompileShader(sh);
        glAttachShader(prog, sh);
        };
    c(GL_VERTEX_SHADER, vs);
    c(GL_FRAGMENT_SHADER, fs);
    glLinkProgram(prog);

    std::vector<glm::vec3> stars;
    for (int i = 0; i < 500; i++) {
        float x = (rand() % 2000 - 1000) / 50.0f;
        float y = (rand() % 2000 - 1000) / 50.0f;
        float z = (rand() % 2000 - 1000) / 50.0f;
        stars.push_back(glm::vec3(x, y, z));
    }
    GLuint starVAO, starVBO;
    glGenVertexArrays(1, &starVAO);
    glGenBuffers(1, &starVBO);
    glBindVertexArray(starVAO);
    glBindBuffer(GL_ARRAY_BUFFER, starVBO);
    glBufferData(GL_ARRAY_BUFFER, stars.size() * 3 * 4, stars.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, 0, (void*)0);
    glEnableVertexAttribArray(0);

    GLuint starProg = glCreateProgram();
    auto sc = [&](GLenum t, const char* s) {
        GLuint sh = glCreateShader(t);
        glShaderSource(sh, 1, &s, 0);
        glCompileShader(sh);
        glAttachShader(starProg, sh);
        };
    sc(GL_VERTEX_SHADER, star_vs);
    sc(GL_FRAGMENT_SHADER, star_fs);
    glLinkProgram(starProg);

    glm::vec3 sun(0);
    float ea = 0, ma = 0;

    while (!glfwWindowShouldClose(w)) {
        float t = glfwGetTime();
        deltaTime = t - lastFrame; lastFrame = t;
        processInput(w);

        if (accelerating && !stoppedAtAlignment) {
            earthSpeed += earthAccel * deltaTime;
            moonSpeed += moonAccel * deltaTime;
        }

        ea += earthSpeed * deltaTime;
        ma += moonSpeed * deltaTime;

        glm::vec3 earth = sun + glm::vec3(cos(ea) * 20, 0, sin(ea) * 10);
        glm::vec3 moon = earth + glm::vec3(cos(ma) * 4, 0, sin(ma) * 4);

        if (accelerating && !stoppedAtAlignment) {
            if (solarEclipse) {
                glm::vec3 SM = glm::normalize(moon - sun);
                glm::vec3 ME = glm::normalize(earth - moon);
                if (glm::dot(SM, ME) > 0.99995f) stoppedAtAlignment = true;
            }
            if (lunarEclipse) {
                glm::vec3 SE = glm::normalize(earth - sun);
                glm::vec3 EM = glm::normalize(moon - earth);
                if (glm::dot(SE, EM) > 0.99995f) stoppedAtAlignment = true;
            }
            if (stoppedAtAlignment) {
                accelerating = false;
                earthSpeed = moonSpeed = 0;
                fixedEarthPos = earth;
                fixedMoonPos = moon;
            }
        }

        if (stoppedAtAlignment) {
            earth = fixedEarthPos;
            moon = fixedMoonPos;
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(starProg);
        glm::mat4 P = glm::perspective(glm::radians(60.f), (float)mode->width / mode->height, 0.1f, 300.f);
        glm::mat4 V = glm::lookAt(camPos, camPos + camFront, camUp);
        glm::mat4 starMVP = P * V;
        glUniformMatrix4fv(glGetUniformLocation(starProg, "MVP"), 1, 0, &starMVP[0][0]);
        glBindVertexArray(starVAO);
        glDrawArrays(GL_POINTS, 0, stars.size());

        glUseProgram(prog);
        glUniform3fv(glGetUniformLocation(prog, "lightPos"), 1, &sun.x);
        glUniform3fv(glGetUniformLocation(prog, "viewPos"), 1, &camPos.x);
        glUniform3fv(glGetUniformLocation(prog, "earthPos"), 1, &earth.x);
        glUniform3fv(glGetUniformLocation(prog, "moonPos"), 1, &moon.x);
        glUniform1f(glGetUniformLocation(prog, "earthR"), 0.6f);
        glUniform1f(glGetUniformLocation(prog, "moonR"), 0.3f);

        auto draw = [&](glm::vec3 p, float s, glm::vec3 c, bool e) {
            glm::mat4 M = glm::scale(glm::translate(glm::mat4(1), p), glm::vec3(s));
            glm::mat4 MVP = P * V * M;
            glUniformMatrix4fv(glGetUniformLocation(prog, "MVP"), 1, 0, &MVP[0][0]);
            glUniformMatrix4fv(glGetUniformLocation(prog, "M"), 1, 0, &M[0][0]);
            glUniform3fv(glGetUniformLocation(prog, "col"), 1, &c.x);
            glUniform1i(glGetUniformLocation(prog, "emissive"), e);
            glBindVertexArray(VAO);
            glDrawElements(GL_TRIANGLES, i.size(), GL_UNSIGNED_INT, 0);
            };

        draw(sun, 1.2, { 1,1,0.7 }, true);
        draw(earth, 0.6, { 0,0.7,1 }, false);
        draw(moon, 0.3, { 0.8,0.8,0.8 }, false);

        glfwSwapBuffers(w);
        glfwPollEvents();
    }
    glfwTerminate();
}
