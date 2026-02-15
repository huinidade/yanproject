#ifndef CAN_THREAD_H
#define CAN_THREAD_H

#include <QThread>
#include <QObject>
#include <QMetaType>

struct VehicleData {
    short accel_x;
    short accel_y;
    short accel_z;
    short temp;
    short gyro_x;
    short gyro_y;
    short gyro_z;
    unsigned short als;
    unsigned short ps;
    unsigned short ir;
    // AHRS & Status
    float roll;
    float pitch;
    float yaw; // Added Yaw
    bool headlamp_on;
    bool crash_warning;
    bool sensor_fault; // New: Flag for sensor health
};
Q_DECLARE_METATYPE(VehicleData)

// Simple Kalman Filter Structure for 1D Angle Estimation
struct SimpleKalman {
    float angle; // The angle calculated by the Kalman filter - part of the 2x1 state vector
    float bias;  // The gyro bias calculated by the Kalman filter - part of the 2x1 state vector
    float P[2][2]; // Error covariance matrix - 2x2 matrix
    
    // Tuning constants
    float Q_angle; // Process noise variance for the angle accelerometer
    float Q_bias;  // Process noise variance for the gyro bias
    float R_measure; // Measurement noise variance - this is actually the variance of the measurement noise

    void init() {
        angle = 0.0f;
        bias = 0.0f;
        P[0][0] = 0.0f; P[0][1] = 0.0f;
        P[1][0] = 0.0f; P[1][1] = 0.0f;
        Q_angle = 0.001f;
        Q_bias  = 0.003f;
        R_measure = 0.03f;
    }

    float getAngle(float newAngle, float newRate, float dt) {
        // Discrete Kalman filter time update equations - Time Update ("Predict")
        // Update xhat - Project the state ahead
        /* Step 1 */
        float rate = newRate - bias;
        angle += dt * rate;

        // Update P - Project the error covariance ahead
        /* Step 2 */
        P[0][0] += dt * (dt*P[1][1] - P[0][1] - P[1][0] + Q_angle);
        P[0][1] -= dt * P[1][1];
        P[1][0] -= dt * P[1][1];
        P[1][1] += Q_bias * dt;

        // Discrete Kalman filter measurement update equations - Measurement Update ("Correct")
        // Calculate Kalman gain - Compute the Kalman gain
        /* Step 4 */
        float S = P[0][0] + R_measure; // Estimate error
        /* Step 5 */
        float K[2]; // Kalman gain - This is a 2x1 vector
        K[0] = P[0][0] / S;
        K[1] = P[1][0] / S;

        // Calculate angle and bias - Update estimate with measurement zk (newAngle)
        /* Step 3 */
        float y = newAngle - angle; // Angle difference
        /* Step 6 */
        angle += K[0] * y;
        bias  += K[1] * y;

        // Calculate estimation error covariance - Update the error covariance
        /* Step 7 */
        float P00_temp = P[0][0];
        float P01_temp = P[0][1];

        P[0][0] -= K[0] * P00_temp;
        P[0][1] -= K[0] * P01_temp;
        P[1][0] -= K[1] * P00_temp;
        P[1][1] -= K[1] * P01_temp;

        return angle;
    };
};

class CanThread : public QThread
{
    Q_OBJECT
public:
    explicit CanThread(QObject *parent = nullptr);
    void stop();

signals:
    void dataReceived(VehicleData data);

protected:
    void run() override;

private:
    bool m_running;
    int m_socket;
    
    // Kalman Instances
    SimpleKalman kalmanRoll;
    SimpleKalman kalmanPitch;
};

#endif // CAN_THREAD_H

