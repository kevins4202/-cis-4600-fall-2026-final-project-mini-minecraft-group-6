#include "shaderprogram.h"
#include <QFile>
#include <QStringBuilder>
#include <iostream>
#include <exception>
#include <QDir>

#include "scene/chunk.h"
#include <stdexcept>

void ShaderProgram::initializeTerrainShader() {
    useMe();
    setUnifVec3("u_SunDirection", glm::normalize(glm::vec3(.5f, 1.f, .75f)));
    setUnifVec3("u_SunColor", glm::vec3(1.f));
    setUnifVec3("u_AmbientColor", glm::vec3(.2f));
    m_terrainPos = context->glGetAttribLocation(prog, "vs_Pos");
    m_terrainNor = context->glGetAttribLocation(prog, "vs_Nor");
    m_terrainCol = context->glGetAttribLocation(prog, "vs_Col");
    m_terrainUV = context->glGetAttribLocation(prog, "vs_UV");
    m_terrainAnimated = context->glGetAttribLocation(prog, "vs_Animated");
    m_terrainStripWidth = context->glGetAttribLocation(prog, "vs_StripWidth");
    m_terrainTexture = context->glGetUniformLocation(prog, "u_Texture");
    m_terrainTime = context->glGetUniformLocation(prog, "u_Time");
    if (m_terrainPos < 0 || m_terrainNor < 0 || m_terrainCol < 0 ||
        m_terrainUV < 0 || m_terrainAnimated < 0 || m_terrainStripWidth < 0 ||
        m_terrainTexture < 0 || m_terrainTime < 0) {
        throw std::runtime_error("Terrain shader is missing an attribute/uniform; check shader compile/link logs and qrc paths");
    }
}

void ShaderProgram::setTerrainTextureUnit(int unit) {
    useMe();
    context->glUniform1i(m_terrainTexture, unit);
}

void ShaderProgram::setTerrainTime(float seconds) {
    useMe();
    context->glUniform1f(m_terrainTime, seconds);
}

void ShaderProgram::drawChunkPass(Chunk &chunk, bool transparent) {
    const int count = transparent ? chunk.transparentIndexCount() : chunk.opaqueIndexCount();
    if (count <= 0) return;
    useMe();
    if (transparent) chunk.bindTransparentBuffers();
    else chunk.bindOpaqueBuffers();

    // Four vec4 records per vertex: position, normal, white tint, UV/animation.
    const GLsizei stride = static_cast<GLsizei>(4 * sizeof(glm::vec4));
    auto attribute = [&](GLint location, GLint size, size_t offset) {
        context->glEnableVertexAttribArray(static_cast<GLuint>(location));
        context->glVertexAttribPointer(static_cast<GLuint>(location), size,
                                          GL_FLOAT, GL_FALSE, stride,
                                          reinterpret_cast<const void *>(offset));
    };
    attribute(m_terrainPos, 4, 0);
    attribute(m_terrainNor, 4, sizeof(glm::vec4));
    attribute(m_terrainCol, 4, 2 * sizeof(glm::vec4));
    attribute(m_terrainUV, 2, 3 * sizeof(glm::vec4));
    attribute(m_terrainAnimated, 1, 3 * sizeof(glm::vec4) + 2 * sizeof(float));
    attribute(m_terrainStripWidth, 1, 3 * sizeof(glm::vec4) + 3 * sizeof(float));

    context->glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    const GLint locations[] = {m_terrainPos, m_terrainNor, m_terrainCol,
                               m_terrainUV, m_terrainAnimated, m_terrainStripWidth};
    for (GLint location : locations) {
        context->glDisableVertexAttribArray(static_cast<GLuint>(location));
    }
}



ShaderProgram::ShaderProgram(OpenGLContext *context)
    : vertShader(), fragShader(), prog(),
      context(context), m_isReloading(true)
{}

void ShaderProgram::destroy() {
    context->glDeleteProgram(prog);
    context->glDeleteShader(vertShader);
    context->glDeleteShader(fragShader);
    m_attribs.clear();
    m_unifs.clear();
}

void ShaderProgram::create(const char *vertfile, const char *fragfile)
{
    // Allocate space on our GPU for a vertex shader and a fragment shader and a shader program to manage the two
    vertShader = context->glCreateShader(GL_VERTEX_SHADER);
    fragShader = context->glCreateShader(GL_FRAGMENT_SHADER);
    prog = context->glCreateProgram();
    // Get the body of text stored in our two .glsl files
    QString qVertSource = qTextFileRead(vertfile);
    QString qFragSource = qTextFileRead(fragfile);

    char* vertSource = new char[qVertSource.size()+1];
    strcpy(vertSource, qVertSource.toStdString().c_str());
    char* fragSource = new char[qFragSource.size()+1];
    strcpy(fragSource, qFragSource.toStdString().c_str());

    // Send the shader text to OpenGL and store it in the shaders specified by the handles vertShader and fragShader
    context->glShaderSource(vertShader, 1, (const char**)&vertSource, 0);
    context->glShaderSource(fragShader, 1, (const char**)&fragSource, 0);
    // Tell OpenGL to compile the shader text stored above
    context->glCompileShader(vertShader);
    context->glCompileShader(fragShader);
    // Check if everything compiled OK
    GLint compiled;
    context->glGetShaderiv(vertShader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        printShaderInfoLog(vertShader);
    }
    context->glGetShaderiv(fragShader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        printShaderInfoLog(fragShader);
    }

    // Tell prog that it manages these particular vertex and fragment shaders
    context->glAttachShader(prog, vertShader);
    context->glAttachShader(prog, fragShader);
    context->glLinkProgram(prog);

    // Check for linking success
    GLint linked;
    context->glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        printLinkInfoLog(prog);
    }

    parseShaderSourceForVariables(vertSource, fragSource);
    delete[] vertSource;
    delete[] fragSource;

}

// This function examines each line of the vertex and fragment shader source
// code for lines that begin with "uniform" or "in", then creates a CPU-side
// handle for that uniform or attribute variable.
void ShaderProgram::parseShaderSourceForVariables(char *vertSource, char *fragSource) {
    QString vs(vertSource);
    QString fs(fragSource);

    // Parse the uniforms and ins of the vertex shader
    QStringList vs_list = vs.split("\n", Qt::SkipEmptyParts);
    for(QString &line : vs_list) {
        QStringList sub = line.split(" ", Qt::SkipEmptyParts);
        if(sub[0] == "uniform") {
            this->addUniform(sub[2].left(sub[2].indexOf(";")).toStdString().c_str());
        }
        if(sub[0] == "in") {
            this->addAttrib(sub[2].left(sub[2].indexOf(";")).toStdString().c_str());
        }
    }
    // Parse the uniforms of the fragment shader
    QStringList fs_list = fs.split("\n", Qt::SkipEmptyParts);
    for(QString &line : fs_list) {
        QStringList sub = line.split(" ", Qt::SkipEmptyParts);
        if(sub[0] == "uniform") {
            this->addUniform(sub[2].left(sub[2].indexOf(";")).toStdString().c_str());
        }
    }
}

void ShaderProgram::useMe() {
    context->glUseProgram(prog);
}

void ShaderProgram::setUnifMat4(std::string name, const glm::mat4 &m) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniformMatrix4fv(handle, 1, GL_FALSE, &m[0][0]);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}
void ShaderProgram::setUnifVec2(std::string name, const glm::vec2 &v) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniform2fv(handle, 1, &v[0]);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}
void ShaderProgram::setUnifVec3(std::string name, const glm::vec3 &v) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniform3fv(handle, 1, &v[0]);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}
void ShaderProgram::setUnifFloat(std::string name, float f) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniform1f(handle, f);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}
void ShaderProgram::setUnifInt(std::string name, int i) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniform1i(handle, i);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}
void ShaderProgram::setUnifArrayInt(std::string name, int offset, int i) {
    useMe();
    try {
        int handle = m_unifs.at(name);
        if(handle != -1) {
            context->glUniform1i(handle + offset, i);
        }
    }
    catch(std::out_of_range &e) {
        std::cout << "Error: could not find shader variable with name " << name << std::endl;
    }
}


//This function, as its name implies, uses the passed in GL widget
void ShaderProgram::draw(Drawable &d) {
    if(d.elemCount(INDEX) < 0) {
        throw std::invalid_argument(
                    "Attempting to draw a Drawable that has not initialized its count variable! Remember to set it to the length of your index array in create()."
                    );
    }
    useMe();

    int handle;
    if ((handle = m_attribs["vs_Pos"]) != -1 && d.bindBuffer(POSITION)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, 0, nullptr);
    }

    if ((handle = m_attribs["vs_Nor"]) != -1 && d.bindBuffer(NORMAL)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, 0, nullptr);
    }

    if ((handle = m_attribs["vs_Col"]) != -1 && d.bindBuffer(COLOR)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, 0, nullptr);
    }

    // Bind the index buffer and then draw shapes from it.
    // This invokes the shader program, which accesses the vertex buffers.
    d.bindBuffer(INDEX);
    context->glDrawElements(d.drawMode(), d.elemCount(INDEX), GL_UNSIGNED_INT, 0);

    if (m_attribs["vs_Pos"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Pos"]);
    if (m_attribs["vs_Nor"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Nor"]);
    if (m_attribs["vs_Col"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Col"]);

    context->printGLErrorLog();
}

void ShaderProgram::drawInterleaved(Drawable &d, bool transparent) {
    const BufferType vertexBuffer = transparent ? TRANSPARENT_INTERLEAVED : INTERLEAVED;
    const BufferType indexBuffer = transparent ? TRANSPARENT_INDEX : INDEX;
    if(d.elemCount(indexBuffer) < 0) {
        throw std::invalid_argument(
                    "Attempting to draw a Drawable that has not initialized its count variable! Remember to set it to the length of your index array in create()."
                    );
    }
    useMe();

    int handle;
    if(d.bindBuffer(vertexBuffer)) {
        GLsizei stride = static_cast<GLsizei>(3 * sizeof(glm::vec4));

        if((handle = m_attribs["vs_Pos"]) != -1) {
            context->glEnableVertexAttribArray(handle);
            context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, stride, nullptr);
        }
        if((handle = m_attribs["vs_Nor"]) != -1) {
            context->glEnableVertexAttribArray(handle);
            context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, stride,
                                           reinterpret_cast<void *>(sizeof(glm::vec4)));
        }
        if((handle = m_attribs["vs_Col"]) != -1) {
            context->glEnableVertexAttribArray(handle);
            context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, stride,
                                           reinterpret_cast<void *>(2 * sizeof(glm::vec4)));
        }
    }

    d.bindBuffer(indexBuffer);
    context->glDrawElements(d.drawMode(), d.elemCount(indexBuffer), GL_UNSIGNED_INT, 0);

    if (m_attribs["vs_Pos"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Pos"]);
    if (m_attribs["vs_Nor"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Nor"]);
    if (m_attribs["vs_Col"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Col"]);

    context->printGLErrorLog();
}

void ShaderProgram::drawInstanced(InstancedDrawable &d) {
    if(d.elemCount(INDEX) < 0) {
        throw std::invalid_argument(
                    "Attempting to draw a Drawable that has not initialized its count variable! Remember to set it to the length of your index array in create()."
                    );
    }
    useMe();

    int handle;
    if ((handle = m_attribs["vs_Pos"]) != -1 && d.bindBuffer(POSITION)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, 0, nullptr);
        context->glVertexAttribDivisor(handle, 0);
    }

    if ((handle = m_attribs["vs_Nor"]) != -1 && d.bindBuffer(NORMAL)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 4, GL_FLOAT, false, 0, nullptr);
        context->glVertexAttribDivisor(handle, 0);
    }

    if ((handle = m_attribs["vs_ColInstanced"]) != -1 && d.bindBuffer(COLOR)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 3, GL_FLOAT, false, 0, nullptr);
        context->glVertexAttribDivisor(handle, 1);
    }

    if ((handle = m_attribs["vs_OffsetInstanced"]) != -1 && d.bindBuffer(INSTANCED_OFFSET)) {
        context->glEnableVertexAttribArray(handle);
        context->glVertexAttribPointer(handle, 3, GL_FLOAT, false, 0, nullptr);
        context->glVertexAttribDivisor(handle, 1);
    }

    // Bind the index buffer and then draw shapes from it.
    // This invokes the shader program, which accesses the vertex buffers.
    d.bindBuffer(INDEX);
    context->glDrawElementsInstanced(d.drawMode(), d.elemCount(INDEX), GL_UNSIGNED_INT, 0, d.instanceCount());

    if (m_attribs["vs_Pos"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Pos"]);
    if (m_attribs["vs_Nor"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_Nor"]);
    if (m_attribs["vs_ColInstanced"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_ColInstanced"]);
    if (m_attribs["vs_OffsetInstanced"] != -1) context->glDisableVertexAttribArray(m_attribs["vs_OffsetInstanced"]);

    context->printGLErrorLog();
}

char* ShaderProgram::textFileRead(const char* fileName) {
    char* text = nullptr;

    if (fileName != NULL) {
        FILE *file = fopen(fileName, "rt");

        if (file != NULL) {
            fseek(file, 0, SEEK_END);
            int count = ftell(file);
            rewind(file);

            if (count > 0) {
                text = (char*)malloc(sizeof(char) * (count + 1));
                count = fread(text, sizeof(char), count, file);
                text[count] = '\0';	//cap off the string with a terminal symbol, fixed by Cory
            }
            fclose(file);
        }
    }
    return text;
}

QString ShaderProgram::qTextFileRead(const char *fileName)
{
    QString text;
    QFile file(fileName);
    if(file.open(QFile::ReadOnly))
    {
        QTextStream in(&file);
        text = in.readAll();
        text.append('\0');
    }
    return text;
}

void ShaderProgram::printShaderInfoLog(int shader)
{
    int infoLogLen = 0;
    int charsWritten = 0;
    GLchar *infoLog;

    context->glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &infoLogLen);

    // should additionally check for OpenGL errors here

    if (infoLogLen > 0)
    {
        infoLog = new GLchar[infoLogLen];
        // error check for fail to allocate memory omitted
        context->glGetShaderInfoLog(shader,infoLogLen, &charsWritten, infoLog);
        qDebug() << "ShaderInfoLog:" << "\n" << infoLog << "\n";
        delete [] infoLog;
    }

    // should additionally check for OpenGL errors here
}

void ShaderProgram::printLinkInfoLog(int prog)
{
    int infoLogLen = 0;
    int charsWritten = 0;
    GLchar *infoLog;

    context->glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &infoLogLen);

    // should additionally check for OpenGL errors here

    if (infoLogLen > 0) {
        infoLog = new GLchar[infoLogLen];
        // error check for fail to allocate memory omitted
        context->glGetProgramInfoLog(prog, infoLogLen, &charsWritten, infoLog);
        qDebug() << "LinkInfoLog:" << "\n" << infoLog << "\n";
        delete [] infoLog;
    }
}
