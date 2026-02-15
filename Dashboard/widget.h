#ifndef WIDGET_H
#define WIDGET_H

#include <QWidget>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <math.h> // For sin, cos
#include "can_thread.h"

struct Point3D { float x, y, z; };
struct Point2D { float x, y; };

// 3D Rendering Class for Wireframe Cube
class CubeRenderer {
public:
    // 8 vertices of a cube
    Point3D vertices[8] = {
        {-1, -1,  1}, { 1, -1,  1}, { 1,  1,  1}, {-1,  1,  1}, // Front
        {-1, -1, -1}, { 1, -1, -1}, { 1,  1, -1}, {-1,  1, -1}  // Back
    };

    // 12 edges connecting the vertices
    int edges[12][2] = {
        {0,1}, {1,2}, {2,3}, {3,0}, // Front face loops
        {4,5}, {5,6}, {6,7}, {7,4}, // Back face loops
        {0,4}, {1,5}, {2,6}, {3,7}  // Connecting edges
    };

    // Project 3D point to 2D screen
    Point2D project(Point3D p, float width, float height) {
        float fov = 200; // Field of View scale
        float viewer_distance = 4; // Distance from camera
        float factor = fov / (viewer_distance + p.z);
        return {p.x * factor + width / 2, -p.y * factor + height / 2};
    }

    // Rotate point in 3D space
    Point3D rotate(Point3D p, float pitch, float roll, float yaw) {
        float radX = pitch * 0.0174532f;
        float radY = yaw   * 0.0174532f; 
        float radZ = roll  * 0.0174532f;

        float sinX = sin(radX), cosX = cos(radX);
        float sinY = sin(radY), cosY = cos(radY);
        float sinZ = sin(radZ), cosZ = cos(radZ);

        // Rotation Matrix Application
        float y1 = p.y * cosX - p.z * sinX;
        float z1 = p.y * sinX + p.z * cosX;
        float x1 = p.x * cosY - z1 * sinY;
        float z2 = p.x * sinY + z1 * cosY;
        
        float x2 = x1 * cosZ - y1 * sinZ;
        float y2 = x1 * sinZ + y1 * cosZ;

        return {x2, y2, z2};
    }
};

// --- Custom Widget for 3D Cube ---
class CubeWidget : public QWidget {
    Q_OBJECT
public:
    explicit CubeWidget(QWidget *parent = nullptr) : QWidget(parent) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMinimumHeight(200);
    }

    void setAttitude(float roll, float pitch, float yaw) {
        m_roll = roll;
        m_pitch = pitch;
        m_yaw = yaw;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#101010")); // Dark background

        CubeRenderer renderer;
        p.setPen(QPen(QColor("#00FF00"), 3)); // Green wireframe

        Point2D projected[8];
        // 1. Calculate rotated and projected points
        for(int i=0; i<8; i++) {
            Point3D rotated = renderer.rotate(renderer.vertices[i], m_pitch, m_roll, m_yaw);
            projected[i] = renderer.project(rotated, width(), height());
        }

        // 2. Draw Edges
        for(int i=0; i<12; i++) {
            Point2D p1 = projected[renderer.edges[i][0]];
            Point2D p2 = projected[renderer.edges[i][1]];
            p.drawLine(p1.x, p1.y, p2.x, p2.y);
        }
        
        // 3. Draw Info Text
        p.setPen(Qt::white);
        p.setFont(QFont("Monospace", 10));
        p.drawText(10, 20, QString("R: %1").arg(m_roll, 0, 'f', 1));
        p.drawText(10, 40, QString("P: %1").arg(m_pitch, 0, 'f', 1));
        p.drawText(10, 60, QString("Y: %1").arg(m_yaw, 0, 'f', 1));
        
        // Front Face Indicator (Red Dot on Vertex 0)
        p.setBrush(Qt::red);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(projected[0].x, projected[0].y), 4, 4);
    }

private:
    float m_roll = 0;
    float m_pitch = 0;
    float m_yaw = 0;
};

// --- Main Widget ---

class Widget : public QWidget
{
    Q_OBJECT

public:
    Widget(QWidget *parent = nullptr);
    ~Widget();
// ... (rest is same)

private slots:
    void updateDashboard(VehicleData data);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    CanThread *m_thread;
    
    // AHRS Data
    float m_roll = 0.0f;
    float m_pitch = 0.0f;
    float m_yaw = 0.0f;
    bool m_headlamp = false;
    bool m_crash = false;

    QLabel *lblTitle;
    
    // UI Elements
    QLabel *lblHeadlampIcon; 
    CubeWidget *m_cube; // Replaced HorizonWidget


    QLabel *lblAccelX;
    QLabel *lblAccelY;
    QLabel *lblAccelZ;
    QLabel *lblGyroX;
    QLabel *lblGyroY;
    QLabel *lblGyroZ;
    QLabel *lblTemp;
    QLabel *lblLight;
    QLabel *lblProx;
    QLabel *lblIR;
};
#endif // WIDGET_H

