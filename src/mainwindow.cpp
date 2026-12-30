/*
 *  Copyright (c) 2020 Jeremy HU <jeremy-at-dust3d dot org>. All rights reserved.
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in all
 *  copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *  SOFTWARE.
 */
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFile>
#include <QFileDevice>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextStream>
#include <QThread>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <cmath>
#include <iostream>
#if defined(Q_OS_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QWinTaskbarButton>
#include <QWinTaskbarProgress>
#elif defined(Q_OS_WIN32)
#include <QWindow>
#include <shobjidl.h>
#endif
#include "aboutwidget.h"
#include "floatnumberwidget.h"
#include "graphicscontainerwidget.h"
#include "intnumberwidget.h"
#include "logbrowser.h"
#include "mainwindow.h"
#include "preferences.h"
#include "previewmeshgenerator.h"
#include "quadmeshgenerator.h"
#include "rendermeshgenerator.h"
#include "theme.h"
#include "util.h"
#include "version.h"
#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

LogBrowser* g_logBrowser = nullptr;
QTextBrowser* g_acknowlegementsWidget = nullptr;
QTextBrowser* g_supportersWidget = nullptr;
QTextBrowser* g_contributorsWidget = nullptr;
AboutWidget* g_aboutWidget = nullptr;
std::map<MainWindow*, QUuid> g_windows;

void outputMessage(QtMsgType type, const QMessageLogContext& context, const QString& msg)
{
    if (g_logBrowser)
        g_logBrowser->outputMessage(type, msg, context.file, context.line);
}

static bool writeObjFile(const QString& filename,
    const std::vector<AutoRemesher::Vector3>& vertices,
    const std::vector<std::vector<size_t>>& faces)
{
    for (const auto& face : faces) {
        if (face.size() < 3)
            return false;
        for (const auto& vertexIndex : face) {
            if (vertexIndex >= vertices.size())
                return false;
        }
    }

    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    QTextStream stream(&file);
    stream << "# " << APP_NAME << " " << APP_HUMAN_VER << "\n";
    stream << "# " << APP_HOMEPAGE_URL << "\n";
    for (const auto& vertex : vertices) {
        stream << "v " << vertex.x() << " " << vertex.y() << " " << vertex.z() << "\n";
    }
    for (const auto& face : faces) {
        stream << "f";
        for (const auto& vertexIndex : face) {
            stream << " " << (1 + vertexIndex);
        }
        stream << "\n";
    }
    stream.flush();
    file.close();
    return stream.status() == QTextStream::Ok && file.error() == QFileDevice::NoError;
}

size_t MainWindow::total()
{
    return g_windows.size();
}

MainWindow::MainWindow()
{
    if (!g_logBrowser) {
        g_logBrowser = new LogBrowser;
        qInstallMessageHandler(&outputMessage);
    }

    g_windows.insert({ this, QUuid::createUuid() });

#if defined(Q_OS_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    m_taskbarButton = new QWinTaskbarButton(this);
#endif

    GraphicsWidget* graphicsWidget = new GraphicsWidget;

    GraphicsContainerWidget* containerWidget = new GraphicsContainerWidget;
    containerWidget->setGraphicsWidget(graphicsWidget);
    QGridLayout* containerLayout = new QGridLayout;
    containerLayout->setSpacing(0);
    containerLayout->setContentsMargins(1, 0, 0, 0);
    containerLayout->addWidget(graphicsWidget);
    containerWidget->setLayout(containerLayout);
    containerWidget->setMinimumSize(400, 400);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));

    QAction* gotoHomepageAction = new QAction(tr("Homepage"), this);
    connect(gotoHomepageAction, &QAction::triggered, this, &MainWindow::gotoHomepage);
    helpMenu->addAction(gotoHomepageAction);

    QAction* viewSourceAction = new QAction(tr("Source Code"), this);
    connect(viewSourceAction, &QAction::triggered, this, &MainWindow::viewSource);
    helpMenu->addAction(viewSourceAction);

    helpMenu->addSeparator();

    QAction* aboutAction = new QAction(tr("About"), this);
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
    helpMenu->addAction(aboutAction);

    QAction* reportIssuesAction = new QAction(tr("Report Issues"), this);
    connect(reportIssuesAction, &QAction::triggered, this, &MainWindow::reportIssues);
    helpMenu->addAction(reportIssuesAction);

    QAction* showDebugDialogAction = new QAction(tr("Debug"), this);
    connect(showDebugDialogAction, &QAction::triggered, g_logBrowser, &LogBrowser::showDialog);
    helpMenu->addAction(showDebugDialogAction);

    helpMenu->addSeparator();

    QAction* seeContributorsAction = new QAction(tr("Contributors"), this);
    connect(seeContributorsAction, &QAction::triggered, this, &MainWindow::showContributors);
    helpMenu->addAction(seeContributorsAction);

    QAction* seeSupportersAction = new QAction(tr("Supporters"), this);
    connect(seeSupportersAction, &QAction::triggered, this, &MainWindow::showSupporters);
    helpMenu->addAction(seeSupportersAction);

    QAction* showAcknowlegementsAction = new QAction(tr("Acknowlegements"), this);
    connect(showAcknowlegementsAction, &QAction::triggered, this, &MainWindow::showAcknowlegements);
    helpMenu->addAction(showAcknowlegementsAction);

    m_modelRenderWidget = new ModelShaderWidget(containerWidget);
    m_modelRenderWidget->setMoveAndZoomByWindow(false);
    m_modelRenderWidget->move(0, 0);
    m_modelRenderWidget->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_modelRenderWidget->toggleWireframe();
    m_modelRenderWidget->disableCullFace();
    m_modelRenderWidget->setEyePosition(QVector3D(0.0, 0.0, -4.0));

    connect(containerWidget, &GraphicsContainerWidget::containerSizeChanged,
        m_modelRenderWidget, &ModelShaderWidget::canvasResized);

    graphicsWidget->setModelWidget(m_modelRenderWidget);
    containerWidget->setModelWidget(m_modelRenderWidget);

    // ============================================================
    // PREVIEW BUTTONS — [source] [decimated] [isotropic] [param] [remesh]
    // (placed in the right sidebar layout below)
    // ============================================================

    auto makePreviewButton = [&](const QString& label) -> QPushButton* {
        QPushButton* btn = new QPushButton(label, containerWidget);
        btn->setFixedHeight(22);
        btn->setStyleSheet(
            "QPushButton {"
            "  color: #191919;"
            "  background-color: #aaebc4;"
            "  border: 1px solid #2a2a2a;"
            "  border-radius: 3px;"
            "  padding: 0 6px;"
            "  font-size: 11px;"
            "}"
            "QPushButton:hover {"
            "  background-color: #8ad4a8;"
            "  border-color: #4a4a4a;"
            "}"
            "QPushButton:pressed {"
            "  background-color: #6dbe8e;"
            "}"
            "QPushButton:checked {"
            "  background-color: #aaebc4;"
            "  color: #191919;"
            "  border: 1px solid #2a2a2a;"
            "}"
            "QPushButton:!checked {"
            "  background-color: rgba(42, 42, 42, 180);"
            "  color: #aaaaaa;"
            "  border: 1px solid #3a3a3a;"
            "}"
            "QPushButton:!checked:hover {"
            "  background-color: rgba(60, 60, 60, 200);"
            "  color: #cccccc;"
            "}");
        btn->setCheckable(true);
        btn->show();
        return btn;
    };

    m_previewSourceButton = makePreviewButton(tr("Source"));
    m_previewDecimateButton = makePreviewButton(tr("Decimated"));
    m_previewIsotropicButton = makePreviewButton(tr("Isotropic"));
    m_previewParamButton = makePreviewButton(tr("Param"));
    m_previewRemeshButton = makePreviewButton(tr("Remeshed"));

    m_previewSourceButton->setEnabled(false);
    m_previewDecimateButton->setEnabled(false);
    m_previewIsotropicButton->setEnabled(false);
    m_previewParamButton->setEnabled(false);
    m_previewRemeshButton->setEnabled(false);

    connect(m_previewSourceButton, &QPushButton::clicked, this, &MainWindow::switchToSourceView);
    connect(m_previewDecimateButton, &QPushButton::clicked, this, &MainWindow::switchToDecimateView);
    connect(m_previewIsotropicButton, &QPushButton::clicked, this, &MainWindow::switchToIsotropicView);
    connect(m_previewParamButton, &QPushButton::clicked, this, &MainWindow::switchToParamView);
    connect(m_previewRemeshButton, &QPushButton::clicked, this, &MainWindow::switchToRemeshView);

    // ============================================================
    // PROGRESS BAR — thin micro-line at top of window
    // ============================================================

    m_progressBar = new QProgressBar;
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(2);
    m_progressBar->hide();

    m_progressContainer = new QWidget;
    m_progressContainer->setFixedHeight(2);
    QVBoxLayout* progressLayout = new QVBoxLayout(m_progressContainer);
    progressLayout->setContentsMargins(0, 0, 0, 0);
    progressLayout->setSpacing(0);
    progressLayout->addWidget(m_progressBar);

    // ============================================================
    // RIGHT-SIDE CONTROLS PANEL
    // ============================================================

    m_sharpEdgeDegreesWidget = new FloatNumberWidget(this, false);
    m_sharpEdgeDegreesWidget->setItemName(tr("Sharp Edge"));
    m_sharpEdgeDegreesWidget->setRange(30.0, 180.0);
    m_sharpEdgeDegreesWidget->setValue(m_sharpEdgeDegrees);
    m_sharpEdgeDegreesWidget->setToolTip(tr("Dihedral angle threshold (degrees). Edges sharper than this are preserved as feature edges."));
    connect(m_sharpEdgeDegreesWidget, &FloatNumberWidget::valueChanged, [=](float value) {
        m_sharpEdgeDegrees = value;
    });

    m_smoothNormalDegreesWidget = new FloatNumberWidget(this, false);
    m_smoothNormalDegreesWidget->setItemName(tr("Smooth Normal"));
    m_smoothNormalDegreesWidget->setRange(0.0, 180.0);
    m_smoothNormalDegreesWidget->setValue(m_smoothNormalDegrees);
    m_smoothNormalDegreesWidget->setToolTip(tr("Smooth normal angle threshold (degrees). 0 = faceted (current behavior), larger values produce a smoother surface during remeshing by respecting the original vertex normals."));
    connect(m_smoothNormalDegreesWidget, &FloatNumberWidget::valueChanged, [=](float value) {
        m_smoothNormalDegrees = value;
    });

    m_adaptivityWidget = new FloatNumberWidget(this, false);
    m_adaptivityWidget->setItemName(tr("Adaptivity"));
    m_adaptivityWidget->setRange(0.0, 1.0);
    m_adaptivityWidget->setValue(m_adaptivity);
    m_adaptivityWidget->setToolTip(tr("Curvature-adaptive quad density. 0 = uniform, 1 = full adaptivity (finer quads in high-curvature areas)."));
    connect(m_adaptivityWidget, &FloatNumberWidget::valueChanged, [=](float value) {
        m_adaptivity = value;
    });

    m_anisotropyWidget = new FloatNumberWidget(this, false);
    m_anisotropyWidget->setItemName(tr("Anisotropy"));
    m_anisotropyWidget->setRange(0.0, 1.0);
    m_anisotropyWidget->setValue(m_anisotropy);
    m_anisotropyWidget->setToolTip(tr("Curvature-adaptive quad elongation. 0 = square quads, 1 = quads stretched along the flatter direction (long on tubes and ridges, square on spheres)."));
    connect(m_anisotropyWidget, &FloatNumberWidget::valueChanged, [=](float value) {
        m_anisotropy = value;
    });

    m_targetQuadCountWidget = new IntNumberWidget(this, false);
    m_targetQuadCountWidget->setItemName(tr("Target Quads"));
    m_targetQuadCountWidget->setRange(1000, 1000000);
    m_targetQuadCountWidget->setValue(m_targetQuadCount);
    connect(m_targetQuadCountWidget, &IntNumberWidget::valueChanged, [=](int value) {
        m_targetQuadCount = value;
    });

    m_targetScalingWidget = new FloatNumberWidget(this, false);
    m_targetScalingWidget->setItemName(tr("Edge Scaling"));
    m_targetScalingWidget->setRange(1.0, 4.0);
    m_targetScalingWidget->setValue(m_targetScaling);
    connect(m_targetScalingWidget, &FloatNumberWidget::valueChanged, [=](float value) {
        m_targetScaling = value;
    });

    //m_modelTypeSelectBox = new QComboBox;
    //m_modelTypeSelectBox->addItem(tr("Organic"));
    //m_modelTypeSelectBox->addItem(tr("Hard surface"));
    //connect(m_modelTypeSelectBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, [&](int index) {
    //    m_modelType = 1 == index ? AutoRemesher::ModelType::HardSurface : AutoRemesher::ModelType::Organic;
    //});
    //m_modelTypeSelectBox->setCurrentIndex(AutoRemesher::ModelType::HardSurface == m_modelType ? 1 : 0);

    // --- Action buttons ---
    QPushButton* loadModelButton = new QPushButton(tr("Open"));
    loadModelButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    connect(loadModelButton, &QPushButton::clicked, this, &MainWindow::loadModel);
    m_loadModelButton = loadModelButton;

    QPushButton* saveMeshButton = new QPushButton(tr("Save"));
    saveMeshButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    saveMeshButton->hide();
    connect(saveMeshButton, &QPushButton::clicked, this, &MainWindow::saveMesh);
    m_saveMeshButton = saveMeshButton;

    QPushButton* regenerateButton = new QPushButton(tr("Regenerate"));
    regenerateButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    regenerateButton->hide();
    connect(regenerateButton, &QPushButton::clicked, this, &MainWindow::generateQuadMesh);
    m_regenerateButton = regenerateButton;

    // --- Controls panel layout ---
    QVBoxLayout* controlsLayout = new QVBoxLayout;
    controlsLayout->setSpacing(2);
    controlsLayout->setContentsMargins(6, 6, 6, 6);

    controlsLayout->addWidget(m_sharpEdgeDegreesWidget);
    controlsLayout->addWidget(m_smoothNormalDegreesWidget);
    controlsLayout->addWidget(m_adaptivityWidget);
    controlsLayout->addWidget(m_anisotropyWidget);
    controlsLayout->addWidget(m_targetQuadCountWidget);
    controlsLayout->addWidget(m_targetScalingWidget);
    //controlsLayout->addWidget(m_modelTypeSelectBox);

    // Result mesh stats (hidden until a mesh is generated)
    m_quadCountLabel = new QLabel(this);
    m_quadCountLabel->setStyleSheet("color: #ffffff; font-size: 11px; padding: 2px 0;");
    m_quadCountLabel->hide();

    m_nonQuadCountLabel = new QLabel(this);
    m_nonQuadCountLabel->setStyleSheet("color: #ffffff; font-size: 11px; padding: 2px 0;");
    m_nonQuadCountLabel->hide();

    m_vertexCountLabel = new QLabel(this);
    m_vertexCountLabel->setStyleSheet("color: #ffffff; font-size: 11px; padding: 2px 0;");
    m_vertexCountLabel->hide();

    // The 2px bar alone cannot say which of the twenty odd steps is running, and
    // the longer ones take seconds, so name the step next to the percentage.
    m_progressStatusLabel = new QLabel(this);
    m_progressStatusLabel->setStyleSheet("color: #9a9a9a; font-size: 11px; padding: 2px 0;");
    m_progressStatusLabel->setWordWrap(true);
    m_progressStatusLabel->hide();

    // Toolbar rows at bottom
    QHBoxLayout* toolbarLayout = new QHBoxLayout;
    toolbarLayout->setSpacing(4);
    toolbarLayout->setContentsMargins(0, 12, 0, 0);
    toolbarLayout->addWidget(loadModelButton, 1);
    toolbarLayout->addWidget(regenerateButton, 1);
    controlsLayout->addLayout(toolbarLayout);

    QHBoxLayout* saveLayout = new QHBoxLayout;
    saveLayout->setSpacing(0);
    saveLayout->setContentsMargins(0, 2, 0, 0);
    saveLayout->addWidget(saveMeshButton, 1);
    controlsLayout->addLayout(saveLayout);

    controlsLayout->addStretch();

    controlsLayout->addWidget(m_progressStatusLabel);
    controlsLayout->addWidget(m_quadCountLabel);
    controlsLayout->addWidget(m_nonQuadCountLabel);
    controlsLayout->addWidget(m_vertexCountLabel);

    // Preview overlay buttons in a row at bottom of sidebar
    controlsLayout->addSpacing(8);
    QHBoxLayout* previewButtonsLayout = new QHBoxLayout;
    previewButtonsLayout->setSpacing(4);
    previewButtonsLayout->addWidget(m_previewSourceButton);
    previewButtonsLayout->addWidget(m_previewDecimateButton);
    previewButtonsLayout->addWidget(m_previewIsotropicButton);
    previewButtonsLayout->addWidget(m_previewParamButton);
    previewButtonsLayout->addWidget(m_previewRemeshButton);
    controlsLayout->addLayout(previewButtonsLayout);

    QWidget* controlsPanel = new QWidget;
    controlsPanel->setLayout(controlsLayout);
    controlsPanel->setFixedWidth(400);
    controlsPanel->setObjectName("controlsPanel");
    controlsPanel->setStyleSheet(
        "#controlsPanel {"
        "  background-color: #242424;"
        "  border: 1px solid #2a2a2a;"
        "  border-radius: 4px;"
        "}");

    // ============================================================
    // CANVAS AREA
    // ============================================================

    QLabel* verticalLogoLabel = new QLabel;
    QImage verticalLogoImage;
    verticalLogoImage.load(":/resources/dust3d-vertical.png");
    verticalLogoLabel->setPixmap(QPixmap::fromImage(verticalLogoImage));

    QHBoxLayout* logoLayout = new QHBoxLayout;
    logoLayout->addWidget(verticalLogoLabel);
    logoLayout->setContentsMargins(0, 0, 0, 0);

    QVBoxLayout* mainLeftLayout = new QVBoxLayout;
    mainLeftLayout->setSpacing(0);
    mainLeftLayout->setContentsMargins(0, 0, 0, 0);
    mainLeftLayout->addStretch();
    mainLeftLayout->addLayout(logoLayout);
    mainLeftLayout->addSpacing(10);

    QHBoxLayout* canvasLayout = new QHBoxLayout;
    canvasLayout->setSpacing(0);
    canvasLayout->setContentsMargins(0, 4, 8, 4);
    canvasLayout->addLayout(mainLeftLayout);
    canvasLayout->addWidget(containerWidget);
    canvasLayout->addSpacing(6);
    canvasLayout->addWidget(controlsPanel);

    // ============================================================
    // MAIN LAYOUT
    // ============================================================

    QVBoxLayout* mainLayout = new QVBoxLayout;
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    mainLayout->addWidget(m_progressContainer);
    mainLayout->addLayout(canvasLayout, 1);

    QWidget* centralWidget = new QWidget;
    centralWidget->setLayout(mainLayout);

    setCentralWidget(centralWidget);
    updateTitle();
}

void MainWindow::updateButtonStates()
{
    if (nullptr == m_quadMeshGenerator && !m_quadMeshResultIsDirty) {
        m_loadModelButton->setEnabled(true);
        m_targetScalingWidget->setEnabled(true);
        m_targetQuadCountWidget->setEnabled(true);
        m_sharpEdgeDegreesWidget->setEnabled(true);
        m_smoothNormalDegreesWidget->setEnabled(true);
        m_adaptivityWidget->setEnabled(true);
        m_anisotropyWidget->setEnabled(true);
        //m_modelTypeSelectBox->setEnabled(true);
        if (nullptr != m_remeshedQuads) {
            m_saveMeshButton->show();
        } else {
            m_saveMeshButton->hide();
        }
        if (!m_originalVertices.empty()) {
            m_regenerateButton->show();
            m_regenerateButton->setEnabled(true);
        } else {
            m_regenerateButton->hide();
        }
        m_progressBar->hide();
        m_progressStatusLabel->hide();
    } else {
        m_loadModelButton->setEnabled(false);
        m_saveMeshButton->hide();
        m_regenerateButton->setEnabled(false);
        m_targetScalingWidget->setDisabled(true);
        m_targetQuadCountWidget->setDisabled(true);
        m_sharpEdgeDegreesWidget->setDisabled(true);
        m_smoothNormalDegreesWidget->setDisabled(true);
        m_adaptivityWidget->setDisabled(true);
        m_anisotropyWidget->setDisabled(true);
        //m_modelTypeSelectBox->setDisabled(true);
    }

    // Update preview button availability
    m_previewSourceButton->setEnabled(m_sourceRenderMesh != nullptr);
    m_previewDecimateButton->setEnabled(m_decimatedRenderMesh != nullptr);
    m_previewIsotropicButton->setEnabled(m_isotropicRenderMesh != nullptr);
    m_previewParamButton->setEnabled(m_paramRenderMesh != nullptr);
    m_previewRemeshButton->setEnabled(m_remeshRenderMesh != nullptr);
}

bool MainWindow::loadObj(const QString& filename)
{
    tinyobj::attrib_t attributes;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    qDebug() << "loadObj:" << filename;

    bool loadSuccess = tinyobj::LoadObj(&attributes, &shapes, &materials, &warn, &err, filename.toUtf8().constData());
    if (!warn.empty()) {
        qDebug() << "WARN:" << warn.c_str();
    }
    if (!err.empty()) {
        qDebug() << err.c_str();
    }
    if (!loadSuccess) {
        return false;
    }

    if (attributes.vertices.size() % 3 != 0) {
        qDebug() << "Invalid OBJ vertex array size:" << attributes.vertices.size();
        return false;
    }

    std::vector<AutoRemesher::Vector3> vertices(attributes.vertices.size() / 3);
    for (size_t i = 0, j = 0; i < vertices.size(); ++i) {
        auto& dest = vertices[i];
        dest.setX(attributes.vertices[j++]);
        dest.setY(attributes.vertices[j++]);
        dest.setZ(attributes.vertices[j++]);
    }

    std::vector<std::vector<size_t>> triangles;
    auto addTriangle = [&](const tinyobj::index_t* indices) {
        std::vector<size_t> triangle;
        triangle.reserve(3);
        for (size_t i = 0; i < 3; ++i) {
            int vertexIndex = indices[i].vertex_index;
            if (vertexIndex < 0 || static_cast<size_t>(vertexIndex) >= vertices.size()) {
                qDebug() << "Invalid OBJ vertex index:" << vertexIndex;
                return false;
            }
            triangle.push_back(static_cast<size_t>(vertexIndex));
        }
        if (triangle[0] == triangle[1] || triangle[1] == triangle[2] || triangle[2] == triangle[0])
            return true;
        if (AutoRemesher::Vector3::area(vertices[triangle[0]], vertices[triangle[1]], vertices[triangle[2]]) <= 0.0)
            return true;
        triangles.push_back(triangle);
        return true;
    };

    for (const auto& shape : shapes) {
        size_t indexOffset = 0;
        if (shape.mesh.num_face_vertices.empty()) {
            if (shape.mesh.indices.size() % 3 != 0) {
                qDebug() << "Invalid OBJ index count:" << shape.mesh.indices.size();
                return false;
            }
            for (; indexOffset < shape.mesh.indices.size(); indexOffset += 3) {
                if (!addTriangle(&shape.mesh.indices[indexOffset]))
                    return false;
            }
            continue;
        }

        for (const auto& faceVertexCount : shape.mesh.num_face_vertices) {
            if (indexOffset + faceVertexCount > shape.mesh.indices.size()) {
                qDebug() << "Invalid OBJ face index range";
                return false;
            }
            if (faceVertexCount != 3) {
                qDebug() << "Expected triangulated OBJ face, got vertex count:" << faceVertexCount;
                return false;
            }
            if (!addTriangle(&shape.mesh.indices[indexOffset]))
                return false;
            indexOffset += faceVertexCount;
        }
        if (indexOffset != shape.mesh.indices.size()) {
            qDebug() << "OBJ face/index counts do not match";
            return false;
        }
    }

    if (vertices.empty() || triangles.empty()) {
        qDebug() << "OBJ contains no remeshable triangles";
        return false;
    }

    // Reset preview state only after confirming the replacement mesh is valid.
    delete m_sourceRenderMesh;
    m_sourceRenderMesh = nullptr;
    delete m_decimatedRenderMesh;
    m_decimatedRenderMesh = nullptr;
    delete m_isotropicRenderMesh;
    m_isotropicRenderMesh = nullptr;
    delete m_paramRenderMesh;
    m_paramRenderMesh = nullptr;
    delete m_remeshRenderMesh;
    m_remeshRenderMesh = nullptr;
    m_decimatedVertices.clear();
    m_decimatedTriangles.clear();
    m_isotropicVertices.clear();
    m_isotropicTriangles.clear();
    m_isotropicTriangleUvs.clear();
    m_isotropicOriginalTriangleUvs.clear();
    m_isotropicExtractedConnectionMoved.clear();
    m_isotropicSingularVertices.clear();
    m_isotropicExtractedConnections.clear();
    delete m_remeshedVertices;
    m_remeshedVertices = nullptr;
    delete m_remeshedQuads;
    m_remeshedQuads = nullptr;
    m_previewMode = PreviewSource;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(false);

    m_originalVertices = vertices;
    m_originalTriangles = triangles;

    qDebug() << "m_originalVertices.size():" << m_originalVertices.size();
    qDebug() << "m_originalTriangles.size():" << m_originalTriangles.size();

    m_renderQueue.push({ m_originalVertices,
        m_originalTriangles });
    checkRenderQueue();

    return true;
}

void MainWindow::loadModel()
{
    if (!m_saved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to load another file and lose the unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }

    if (m_inProgress) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to load another file and lose the in progress operations?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }

    QString filename = QFileDialog::getOpenFileName(this, QString(), QString(),
        tr("Wavefront (*.obj)"));
    if (filename.isEmpty())
        return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    bool objLoaded = loadObj(filename);
    QApplication::restoreOverrideCursor();

    if (objLoaded) {
        setCurrentFilename(filename);

        generateQuadMesh();
    }
}

void MainWindow::setCurrentFilename(const QString& filename)
{
    m_currentFilename = filename;
    m_saved = true;
    updateTitle();
}

void MainWindow::saveMesh()
{
    if (nullptr == m_remeshedVertices || nullptr == m_remeshedQuads)
        return;

    QString filename = QFileDialog::getSaveFileName(this, QString(), QString(),
        tr("Wavefront (*.obj)"));
    if (filename.isEmpty()) {
        return;
    }

    if (!filename.endsWith(".obj"))
        filename += ".obj";

    if (!writeObjFile(filename, *m_remeshedVertices, *m_remeshedQuads)) {
        QMessageBox::critical(this, APP_NAME, tr("Failed to save OBJ file."));
        return;
    }

    m_saved = true;
    updateTitle();
}

void MainWindow::updateTitle()
{
    QString appName = APP_NAME;
    QString appVer = APP_HUMAN_VER;
    setWindowTitle(QString("%1 %2 %3%4").arg(appName).arg(appVer).arg(m_currentFilename).arg(m_saved ? "" : "*"));
}

void MainWindow::switchToSourceView()
{
    m_previewMode = PreviewSource;
    m_previewSourceButton->setChecked(true);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(false);
    if (m_sourceRenderMesh)
        m_modelRenderWidget->updateMesh(new ModelShaderMesh(*m_sourceRenderMesh));
}

void MainWindow::switchToDecimateView()
{
    m_previewMode = PreviewDecimate;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(true);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(false);
    if (m_decimatedRenderMesh)
        m_modelRenderWidget->updateMesh(new ModelShaderMesh(*m_decimatedRenderMesh));
}

void MainWindow::switchToIsotropicView()
{
    m_previewMode = PreviewIsotropic;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(true);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(false);
    if (m_isotropicRenderMesh)
        m_modelRenderWidget->updateMesh(new ModelShaderMesh(*m_isotropicRenderMesh));
}

void MainWindow::switchToParamView()
{
    m_previewMode = PreviewParam;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(true);
    m_previewRemeshButton->setChecked(false);
    if (m_paramRenderMesh)
        m_modelRenderWidget->updateMesh(new ModelShaderMesh(*m_paramRenderMesh));
}

void MainWindow::switchToRemeshView()
{
    m_previewMode = PreviewRemesh;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(true);
    if (m_remeshRenderMesh)
        m_modelRenderWidget->updateMesh(new ModelShaderMesh(*m_remeshRenderMesh));
}

void MainWindow::updateProgress(float progress)
{
#if defined(Q_OS_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    m_taskbarButton->progress()->setValue((int)(progress * 100));
#elif defined(Q_OS_WIN32)
    if (nullptr != m_taskbarList) {
        QWindow* handle = windowHandle();
        if (nullptr != handle) {
            HWND hwnd = reinterpret_cast<HWND>(handle->winId());
            if (progress >= 1.0f) {
                m_taskbarList->SetProgressState(hwnd, TBPF_NOPROGRESS);
            } else {
                m_taskbarList->SetProgressState(hwnd, TBPF_NORMAL);
                m_taskbarList->SetProgressValue(hwnd, static_cast<ULONGLONG>(progress * 1000), 1000);
            }
        }
    }
#endif
}

void MainWindow::updateProgressDetailed(float progress, const QString& status)
{
    const int percent = (int)(progress * 100);
    m_progressBar->setValue(percent);
    m_progressBar->show();
    m_progressStatusLabel->setText(status.isEmpty()
            ? QString("%1%").arg(percent)
            : QString("%1%  %2").arg(percent).arg(status));
    m_progressStatusLabel->show();
}

MainWindow::~MainWindow()
{
    g_windows.erase(this);
    delete m_sourceRenderMesh;
    delete m_decimatedRenderMesh;
    delete m_isotropicRenderMesh;
    delete m_paramRenderMesh;
    delete m_remeshRenderMesh;
#if defined(Q_OS_WIN32) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (nullptr != m_taskbarList) {
        m_taskbarList->Release();
        m_taskbarList = nullptr;
    }
#endif
}

ModelShaderWidget* MainWindow::modelRenderWidget() const
{
    return m_modelRenderWidget;
}

void MainWindow::showSupporters()
{
    if (!g_supportersWidget) {
        g_supportersWidget = new QTextBrowser;
        g_supportersWidget->setWindowTitle(unifiedWindowTitle(tr("Supporters")));
        g_supportersWidget->setMinimumSize(QSize(320, 280));
        QFile supporters(":/SUPPORTERS");
        supporters.open(QFile::ReadOnly | QFile::Text);
        g_supportersWidget->setHtml("<h1>SUPPORTERS</h1><pre>" + supporters.readAll() + "</pre>");
    }
    g_supportersWidget->show();
    g_supportersWidget->activateWindow();
    g_supportersWidget->raise();
}

void MainWindow::showContributors()
{
    if (!g_contributorsWidget) {
        g_contributorsWidget = new QTextBrowser;
        g_contributorsWidget->setWindowTitle(unifiedWindowTitle(tr("Contributors")));
        g_contributorsWidget->setMinimumSize(QSize(320, 280));
        QFile authors(":/AUTHORS");
        authors.open(QFile::ReadOnly | QFile::Text);
        QFile contributors(":/CONTRIBUTORS");
        contributors.open(QFile::ReadOnly | QFile::Text);
        g_contributorsWidget->setHtml("<h1>AUTHORS</h1><pre>" + authors.readAll() + "</pre><h1>CONTRIBUTORS</h1><pre>" + contributors.readAll() + "</pre>");
    }
    g_contributorsWidget->show();
    g_contributorsWidget->activateWindow();
    g_contributorsWidget->raise();
}

void MainWindow::showAcknowlegements()
{
    if (!g_acknowlegementsWidget) {
        g_acknowlegementsWidget = new QTextBrowser;
        g_acknowlegementsWidget->setWindowTitle(unifiedWindowTitle(tr("Acknowlegements")));
        g_acknowlegementsWidget->setMinimumSize(QSize(640, 380));
        QFile file(":/ACKNOWLEDGEMENTS.html");
        file.open(QFile::ReadOnly | QFile::Text);
        QTextStream stream(&file);
        g_acknowlegementsWidget->setHtml(stream.readAll());
    }
    g_acknowlegementsWidget->show();
    g_acknowlegementsWidget->activateWindow();
    g_acknowlegementsWidget->raise();
}

void MainWindow::viewSource()
{
    QString url = APP_REPOSITORY_URL;
    qDebug() << "viewSource:" << url;
    QDesktopServices::openUrl(QUrl(url));
}

void MainWindow::gotoHomepage()
{
    QString url = APP_HOMEPAGE_URL;
    qDebug() << "gotoHomepage:" << url;
    QDesktopServices::openUrl(QUrl(url));
}

void MainWindow::reportIssues()
{
    QString url = APP_ISSUES_URL;
    qDebug() << "reportIssues:" << url;
    QDesktopServices::openUrl(QUrl(url));
}

void MainWindow::showAbout()
{
    if (!g_aboutWidget) {
        g_aboutWidget = new AboutWidget;
    }
    g_aboutWidget->show();
    g_aboutWidget->activateWindow();
    g_aboutWidget->raise();
}

void MainWindow::showEvent(QShowEvent* event)
{
#if defined(Q_OS_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    m_taskbarButton->setWindow(windowHandle());
    m_taskbarButton->progress()->setVisible(true);
#elif defined(Q_OS_WIN32)
    if (nullptr == m_taskbarList) {
        if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                IID_ITaskbarList3, reinterpret_cast<void**>(&m_taskbarList)))) {
            if (FAILED(m_taskbarList->HrInit())) {
                m_taskbarList->Release();
                m_taskbarList = nullptr;
            }
        }
    }
#endif

    event->accept();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!m_saved) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to close while there are unsaved changes?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer == QMessageBox::No) {
            event->ignore();
            return;
        }
    }

    if (m_inProgress) {
        QMessageBox::StandardButton answer = QMessageBox::question(this,
            APP_NAME,
            tr("Do you really want to close while there are in progress operations?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer == QMessageBox::No) {
            event->ignore();
            return;
        }
    }

    QSize saveSize;
    if (!isMaximized())
        saveSize = size();
    Preferences::instance().setMainWindowSize(saveSize);

    event->accept();
}

void MainWindow::checkRenderQueue()
{
    if (nullptr != m_renderMeshGenerator)
        return;

    if (m_renderQueue.empty())
        return;

    qDebug() << "Generate render mesh...";

    QThread* thread = new QThread;

    const auto& item = m_renderQueue.front();
    m_renderMeshGenerator = new RenderMeshGenerator(item.vertices, item.faces);
    m_renderQueue.pop();
    m_renderMeshGenerator->moveToThread(thread);
    connect(thread, &QThread::started, m_renderMeshGenerator, &RenderMeshGenerator::process);
    connect(m_renderMeshGenerator, &RenderMeshGenerator::finished, this, &MainWindow::renderMeshReady);
    connect(m_renderMeshGenerator, &RenderMeshGenerator::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();
}

void MainWindow::renderMeshReady()
{
    ModelShaderMesh* renderMesh = m_renderMeshGenerator->takeRenderMesh();

    qDebug() << "Render mesh ready";

    delete m_renderMeshGenerator;
    m_renderMeshGenerator = nullptr;

    // Save a copy of the mesh being displayed, then pass ownership to the binder
    if (nullptr == m_remeshedVertices && nullptr == m_remeshedQuads) {
        // This is the source mesh being displayed
        delete m_sourceRenderMesh;
        m_sourceRenderMesh = new ModelShaderMesh(*renderMesh);
        m_previewMode = PreviewSource;
        m_previewSourceButton->setChecked(true);
        m_previewDecimateButton->setChecked(false);
        m_previewIsotropicButton->setChecked(false);
        m_previewParamButton->setChecked(false);
        m_previewRemeshButton->setChecked(false);
    } else {
        // This is the remesh result being displayed — save a copy
        delete m_remeshRenderMesh;
        m_remeshRenderMesh = new ModelShaderMesh(*renderMesh);

        // Now generate isotropic (voxel) and param preview meshes
        generatePreviewMeshes();
    }

    m_modelRenderWidget->updateMesh(renderMesh);

    updateButtonStates();

    checkRenderQueue();
}

void MainWindow::generatePreviewMeshes()
{
    if (nullptr != m_previewMeshGenerator)
        return;

    QThread* thread = new QThread;
    m_previewMeshGenerator = new PreviewMeshGenerator(
        m_decimatedVertices, m_decimatedTriangles,
        m_isotropicVertices, m_isotropicTriangles, m_isotropicTriangleUvs,
        m_isotropicOriginalTriangleUvs,
        m_isotropicSingularVertices, m_isotropicExtractedConnections,
        m_isotropicExtractedConnectionMoved);
    m_previewMeshGenerator->moveToThread(thread);
    connect(thread, &QThread::started, m_previewMeshGenerator, &PreviewMeshGenerator::process);
    connect(m_previewMeshGenerator, &PreviewMeshGenerator::finished, this, &MainWindow::previewMeshesReady);
    connect(m_previewMeshGenerator, &PreviewMeshGenerator::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();
}

void MainWindow::previewMeshesReady()
{
    delete m_decimatedRenderMesh;
    m_decimatedRenderMesh = m_previewMeshGenerator->takeDecimatedMesh();

    delete m_isotropicRenderMesh;
    m_isotropicRenderMesh = m_previewMeshGenerator->takeIsotropicMesh();

    delete m_paramRenderMesh;
    m_paramRenderMesh = m_previewMeshGenerator->takeParamMesh();

    delete m_previewMeshGenerator;
    m_previewMeshGenerator = nullptr;

    // Enable preview buttons
    m_previewDecimateButton->setEnabled(nullptr != m_decimatedRenderMesh);
    m_previewIsotropicButton->setEnabled(true);
    m_previewParamButton->setEnabled(true);
    m_previewRemeshButton->setEnabled(true);

    // Show the remesh result by default (master copy stays in m_remeshRenderMesh)
    m_previewMode = PreviewRemesh;
    m_previewSourceButton->setChecked(false);
    m_previewDecimateButton->setChecked(false);
    m_previewIsotropicButton->setChecked(false);
    m_previewParamButton->setChecked(false);
    m_previewRemeshButton->setChecked(true);
    m_modelRenderWidget->updateMesh(
        m_remeshRenderMesh ? new ModelShaderMesh(*m_remeshRenderMesh) : new ModelShaderMesh);
}

void MainWindow::setHeadlessParams(const QString& inputPath, const QString& outputPath,
    int targetQuads, double edgeScaling,
    double sharpEdgeDegrees, double smoothNormalDegrees,
    double adaptivity,
    double anisotropy)
{
    m_headlessMode = true;
    m_headlessOutputPath = outputPath;
    m_currentFilename = inputPath;
    m_targetQuadCount = targetQuads;
    m_targetScaling = static_cast<float>(edgeScaling);
    m_sharpEdgeDegrees = static_cast<float>(sharpEdgeDegrees);
    m_smoothNormalDegrees = static_cast<float>(smoothNormalDegrees);
    m_adaptivity = static_cast<float>(adaptivity);
    m_anisotropy = static_cast<float>(anisotropy);
}

bool MainWindow::saveMeshToFile(const QString& filename)
{
    if (nullptr == m_remeshedVertices || nullptr == m_remeshedQuads)
        return false;

    return writeObjFile(filename, *m_remeshedVertices, *m_remeshedQuads);
}

bool MainWindow::runHeadless()
{
    m_headlessTimer.start();

    // Load the input file and generate the quad mesh without UI dialogs
    QApplication::setOverrideCursor(Qt::WaitCursor);
    bool objLoaded = loadObj(m_currentFilename);
    QApplication::restoreOverrideCursor();

    if (!objLoaded) {
        std::cerr << "Error: Failed to load " << m_currentFilename.toStdString() << std::endl;
        return false;
    }

    // Start generation
    if (nullptr != m_quadMeshGenerator) {
        m_quadMeshResultIsDirty = true;
        return true;
    }

    m_quadMeshResultIsDirty = false;
    m_saved = true;
    m_inProgress = true;

    QThread* thread = new QThread;

    QuadMeshGenerator::Parameters parameters;

    parameters.targetTriangleCount = m_targetQuadCount * 2;
    parameters.scaling = m_targetScaling;
    parameters.modelType = m_modelType;
    parameters.adaptivity = m_adaptivity;
    parameters.anisotropy = m_anisotropy;
    parameters.sharpEdgeDegrees = m_sharpEdgeDegrees;
    parameters.smoothNormalDegrees = m_smoothNormalDegrees;

    m_quadMeshGenerator = new QuadMeshGenerator(m_originalVertices, m_originalTriangles);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::reportProgress, this, &MainWindow::updateProgress);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::reportProgressDetailed, this, &MainWindow::updateProgressDetailed);
    m_quadMeshGenerator->setParameters(parameters);
    m_quadMeshGenerator->moveToThread(thread);
    connect(thread, &QThread::started, m_quadMeshGenerator, &QuadMeshGenerator::process);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::finished, this, &MainWindow::quadMeshReady);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();
    return true;
}

void MainWindow::generateQuadMesh()
{
    if (nullptr != m_quadMeshGenerator) {
        m_quadMeshResultIsDirty = true;
        return;
    }

    m_quadMeshResultIsDirty = false;
    m_saved = true;
    m_inProgress = true;

    m_quadCountLabel->hide();
    m_nonQuadCountLabel->hide();
    m_vertexCountLabel->hide();

    m_progressBar->setValue(0);
    m_progressBar->show();
    m_progressStatusLabel->setText(tr("0%  Initializing"));
    m_progressStatusLabel->show();

    QThread* thread = new QThread;

    QuadMeshGenerator::Parameters parameters;

    parameters.targetTriangleCount = m_targetQuadCount * 2;
    parameters.scaling = m_targetScaling;
    parameters.modelType = m_modelType;
    parameters.adaptivity = m_adaptivity;
    parameters.anisotropy = m_anisotropy;
    parameters.sharpEdgeDegrees = m_sharpEdgeDegrees;
    parameters.smoothNormalDegrees = m_smoothNormalDegrees;

    m_quadMeshGenerator = new QuadMeshGenerator(m_originalVertices, m_originalTriangles);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::reportProgress, this, &MainWindow::updateProgress);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::reportProgressDetailed, this, &MainWindow::updateProgressDetailed);
    m_quadMeshGenerator->setParameters(parameters);
    m_quadMeshGenerator->moveToThread(thread);
    connect(thread, &QThread::started, m_quadMeshGenerator, &QuadMeshGenerator::process);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::finished, this, &MainWindow::quadMeshReady);
    connect(m_quadMeshGenerator, &QuadMeshGenerator::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, thread, &QThread::deleteLater);
    thread->start();

    updateButtonStates();
    updateTitle();
}

void MainWindow::quadMeshReady()
{
    delete m_remeshedVertices;
    m_remeshedVertices = m_quadMeshGenerator->takeRemeshedVertices();

    delete m_remeshedQuads;
    m_remeshedQuads = m_quadMeshGenerator->takeRemeshedQuads();

    m_saved = false;
    m_inProgress = false;

    // Capture intermediate isotropic mesh data for preview overlays
    m_decimatedVertices = m_quadMeshGenerator->decimatedVertices();
    m_decimatedTriangles = m_quadMeshGenerator->decimatedTriangles();
    m_isotropicVertices = m_quadMeshGenerator->isotropicVertices();
    m_isotropicTriangles = m_quadMeshGenerator->isotropicTriangles();
    m_isotropicTriangleUvs = m_quadMeshGenerator->isotropicTriangleUvs();
    m_isotropicOriginalTriangleUvs = m_quadMeshGenerator->isotropicOriginalTriangleUvs();
    m_isotropicExtractedConnectionMoved = m_quadMeshGenerator->isotropicExtractedConnectionMoved();
    m_isotropicSingularVertices = m_quadMeshGenerator->isotropicSingularVertices();
    m_isotropicExtractedConnections = m_quadMeshGenerator->isotropicExtractedConnections();

    delete m_quadMeshGenerator;
    m_quadMeshGenerator = nullptr;

    if (nullptr != m_remeshedVertices && nullptr != m_remeshedQuads) {
        size_t quadCount = 0;
        size_t nonQuadCount = 0;
        for (const auto& face : *m_remeshedQuads) {
            if (face.size() == 4)
                ++quadCount;
            else
                ++nonQuadCount;
        }
        size_t vertexCount = m_remeshedVertices->size();

        if (m_headlessMode) {
            double elapsed = m_headlessTimer.elapsed() / 1000.0;
            if (!saveMeshToFile(m_headlessOutputPath)) {
                std::cerr << "Error: Failed to write " << m_headlessOutputPath.toStdString() << std::endl;
                QCoreApplication::exit(1);
                return;
            }
            emit headlessFinished(quadCount, nonQuadCount, vertexCount, elapsed);
            return;
        }

        m_quadCountLabel->setText(QString("Quads: %1").arg(quadCount));
        m_nonQuadCountLabel->setText(QString("Non-quads: %1").arg(nonQuadCount));
        m_vertexCountLabel->setText(QString("Vertices: %1").arg(vertexCount));

        m_quadCountLabel->show();
        m_nonQuadCountLabel->show();
        m_vertexCountLabel->show();

        m_renderQueue.push({ *m_remeshedVertices,
            *m_remeshedQuads });
        checkRenderQueue();
    } else {
        if (m_headlessMode) {
            std::cerr << "Error: Remeshing produced no result" << std::endl;
            QCoreApplication::exit(1);
            return;
        }
        m_renderQueue.push({ std::vector<AutoRemesher::Vector3>(),
            std::vector<std::vector<size_t>>() });
        checkRenderQueue();
    }

    if (m_quadMeshResultIsDirty)
        generateQuadMesh();

    updateButtonStates();
    updateTitle();
}
